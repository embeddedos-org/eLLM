// Runs the extension and its chat page in plain node: src/extension.ts is
// transpiled in memory, and the vscode module, the eosllm-cli process and
// the page's DOM are stand-ins. Needs the typescript devDependency.
"use strict";

const childProcess = require("child_process");
const { EventEmitter } = require("events");
const fs = require("fs");
const Module = require("module");
const os = require("os");
const path = require("path");

const ROOT = path.join(__dirname, "..");

/** The process that spawn() returns. Tests decide what it prints. */
class FakeProcess extends EventEmitter {
    constructor(file, args) {
        super();
        Object.assign(this, { file, args, killed: false });
        this.stdout = new EventEmitter();
        this.stdout.setEncoding = () => {};
        this.stderr = new EventEmitter();
    }
    kill() { this.killed = true; return true; }
    print(record) { this.stdout.emit("data", JSON.stringify(record) + "\n"); }
    end(code) { this.emit("close", code); }
}

function loadExtension(vscode, procs) {
    const ts = require("typescript");
    const file = path.join(ROOT, "src", "extension.ts");
    const js = ts.transpileModule(fs.readFileSync(file, "utf8"), {
        compilerOptions: {
            module: ts.ModuleKind.CommonJS,
            target: ts.ScriptTarget.ES2020,
            esModuleInterop: true,
        },
    }).outputText;
    const spawn = (...args) => {
        procs.push(new FakeProcess(...args));
        return procs[procs.length - 1];
    };
    const original = Module._load;
    Module._load = function (request, ...rest) {
        if (request === "vscode") { return vscode; }
        if (request === "child_process") { return { ...childProcess, spawn }; }
        return original.call(this, request, ...rest);
    };
    try {
        const m = new Module(file, module);
        m.filename = file;
        m._compile(js, file);
        return m.exports;
    } finally {
        Module._load = original;
    }
}

/**
 * Activates the extension with a chat view. `bin` says where eosllm-cli is:
 * "setting" (eosllm.binDir), "storage", "extension" (./bin) or "none".
 */
exports.activate = function (t, { bin = "setting", input = "hello" } = {}) {
    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "eosllm-vscode-"));
    t.after(() => fs.rmSync(tmp, { recursive: true, force: true }));
    const exe = process.platform === "win32" ? "eosllm-cli.exe" : "eosllm-cli";
    const dirs = {
        setting: path.join(tmp, "setting"),
        storage: path.join(tmp, "storage", "bin"),
        extension: path.join(tmp, "extension", "bin"),
    };
    if (bin !== "none") {
        fs.mkdirSync(dirs[bin], { recursive: true });
        fs.writeFileSync(path.join(dirs[bin], exe), "");
    }
    fs.writeFileSync(path.join(tmp, "m.gguf"), "");
    const settings = {
        binDir: bin === "setting" ? dirs.setting : "",
        modelPath: path.join(tmp, "m.gguf"),
        maxTokens: 8,
    };

    const h = {
        procs: [], posted: [], errors: [], channels: [], commands: {},
        progress: [], cliPath: path.join(dirs[bin] || "", exe),
    };
    let provider;
    const vscode = {
        StatusBarAlignment: { Left: 1, Right: 2 },
        ProgressLocation: { SourceControl: 1, Window: 10, Notification: 15 },
        Uri: { joinPath: () => ({}) },
        window: {
            createStatusBarItem: () =>
                (h.status = { text: "", show() {}, dispose() {} }),
            registerWebviewViewProvider: (_id, p, options) => {
                provider = p;
                h.viewOptions = options;
                return { dispose() {} };
            },
            showInputBox: async () => input,
            showErrorMessage: async (m) => { h.errors.push(m); },
            createOutputChannel: () => {
                const c = {
                    text: "", show() {}, dispose() {},
                    append(s) { c.text += s; },
                    appendLine(s) { c.text += s + "\n"; },
                };
                h.channels.push(c);
                return c;
            },
            withProgress: (options, task) => {
                const p = { options };
                h.progress.push(p);
                p.result = task({ report() {} }, {
                    onCancellationRequested: (fn) => { p.cancel = fn; },
                });
                return p.result;
            },
        },
        workspace: {
            getConfiguration: () => ({ get: (key) => settings[key] }),
        },
        commands: {
            registerCommand: (id, fn) => {
                h.commands[id] = fn;
                return { dispose() {} };
            },
            executeCommand: async () => undefined,
        },
    };
    const log = t.mock.method(console, "log", () => {});
    t.mock.method(console, "warn", () => {});
    t.mock.method(console, "error", () => {});
    void log;

    h.extension = loadExtension(vscode, h.procs);
    h.extension.activate({
        subscriptions: [],
        globalStorageUri: { fsPath: path.join(tmp, "storage") },
        extensionPath: path.join(tmp, "extension"),
        extensionUri: {},
    });
    provider.resolveWebviewView({
        webview: {
            postMessage: async (m) => { h.posted.push(m); },
            onDidReceiveMessage: (fn) => { h.receive = fn; },
        },
    });
    /** Send a prompt from the chat view; returns the new process. */
    h.send = (prompt) => {
        h.receive({ kind: "send", prompt });
        return h.procs[h.procs.length - 1];
    };
    return h;
};

class Element {
    constructor(attributes = {}) {
        this.attributes = attributes;
        this.children = [];
        this.listeners = {};
        this.value = "";
        this.own = "";
        this.hidden = "hidden" in attributes;
    }
    get textContent() {
        return this.own + this.children.map((c) => c.textContent).join("");
    }
    set textContent(s) { this.own = s; this.children = []; }
    appendChild(c) { this.children.push(c); return c; }
    addEventListener(type, fn) { this.listeners[type] = fn; }
    fire(type, event = {}) { this.listeners[type]({ type, ...event }); }
}

/** Runs the script of chat.html. */
exports.openPage = function () {
    const html = fs.readFileSync(
        path.join(ROOT, "src", "webview", "chat.html"), "utf8");
    const elements = {};
    for (const [, tag] of html.matchAll(/<(\w+[^>]*\sid="[^>]*)>/g)) {
        const attributes = {};
        for (const [, name, value] of tag.matchAll(/\s([\w-]+)(?:="([^"]*)")?/g)) {
            attributes[name] = value ?? "";
        }
        elements[attributes.id] = new Element(attributes);
    }
    const page = { elements, sent: [] };
    const document = {
        getElementById: (id) => elements[id],
        createElement: () => new Element(),
        createTextNode: (s) => ({ textContent: s }),
    };
    const window = {
        addEventListener: (_type, fn) => {
            page.receive = (data) => fn({ data });
        },
    };
    const acquireVsCodeApi = () => ({
        postMessage: (m) => { page.sent.push(m); },
    });
    const script = html.match(/<script>([\s\S]*)<\/script>/)[1];
    new Function("document", "window", "acquireVsCodeApi", script)(
        document, window, acquireVsCodeApi);
    /** Type a prompt and press Send. */
    page.send = (text) => {
        elements.prompt.value = text;
        elements.send.fire("click");
    };
    return page;
};
