// Regression tests for EosllmSession's "done" event (src/extension.ts).
//
// eosllm-cli --stream-jsonl ends a failed run with a "reason":"error"
// terminator and exits 1 (docs/cli.md). The session must report that run
// as done once, not once for the terminator and again for the exit code.
//
// Run: npm test (node --test). Needs the typescript devDependency; the
// extension is transpiled in memory and the vscode module is a stub.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const fs = require("fs");
const os = require("os");
const path = require("path");
const Module = require("module");
const childProcess = require("child_process");
const ts = require("typescript");

const SRC = path.join(__dirname, "..", "src", "extension.ts");

// Load src/extension.ts with stubbed vscode and a spawn() that lets the
// test wait for the CLI process's "close" event.
function loadExtension(vscodeStub, spawned) {
    const js = ts.transpileModule(fs.readFileSync(SRC, "utf8"), {
        compilerOptions: {
            module: ts.ModuleKind.CommonJS,
            target: ts.ScriptTarget.ES2020,
            esModuleInterop: true,
        },
    }).outputText;
    const cp = {
        ...childProcess,
        spawn: (...args) => {
            const proc = childProcess.spawn(...args);
            spawned.push(new Promise((resolve) => {
                // Registered before the extension's own listener, so
                // waiting one more turn lets that listener run first.
                proc.on("close", () => setImmediate(resolve));
            }));
            return proc;
        },
    };
    const origLoad = Module._load;
    Module._load = function (request, parent, isMain) {
        if (request === "vscode") return vscodeStub;
        if (request === "child_process") return cp;
        return origLoad.call(this, request, parent, isMain);
    };
    try {
        const m = new Module(SRC, module);
        m.filename = SRC;
        m.paths = Module._nodeModulePaths(path.dirname(SRC));
        m._compile(js, SRC);
        return m.exports;
    } finally {
        Module._load = origLoad;
    }
}

// A fake eosllm-cli: prints the given stdout and exits with the code.
function fakeCli(dir, stdout, code) {
    const script = path.join(dir, "eosllm-cli");
    fs.writeFileSync(script,
        "#!" + process.execPath + "\n" +
        "process.stdout.write(" + JSON.stringify(stdout) + ");\n" +
        "process.exitCode = " + code + ";\n");
    fs.chmodSync(script, 0o755);
}

// Run the "eosllm: Run prompt" command against the fake CLI and return
// the lines it writes to the output channel.
async function runPrompt(stdout, code) {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "eosllm-vscode-"));
    try {
        fakeCli(dir, stdout, code);
        const model = path.join(dir, "model.gguf");
        fs.writeFileSync(model, "");
        const lines = [];
        const commands = {};
        const spawned = [];
        const disposable = { dispose() {} };
        const vscodeStub = {
            StatusBarAlignment: { Right: 2 },
            window: {
                createStatusBarItem: () => ({ text: "", show() {}, dispose() {} }),
                registerWebviewViewProvider: () => disposable,
                showInputBox: async () => "hello",
                showErrorMessage: async (msg) => { throw new Error(msg); },
                createOutputChannel: () => ({
                    show() {},
                    append: (s) => lines.push(s),
                    appendLine: (s) => lines.push(s + "\n"),
                }),
            },
            workspace: {
                getConfiguration: () => ({
                    get: (key) => ({ binDir: dir, modelPath: model, maxTokens: 8 })[key],
                }),
            },
            commands: {
                registerCommand: (id, fn) => { commands[id] = fn; return disposable; },
                executeCommand: async () => undefined,
            },
            Uri: { joinPath: () => ({}) },
        };
        const ext = loadExtension(vscodeStub, spawned);
        const origLog = console.log;
        const origErr = console.error;
        console.log = () => {};
        console.error = () => {};
        try {
            ext.activate({
                subscriptions: [],
                globalStorageUri: { fsPath: dir },
                extensionUri: {},
                extensionPath: dir,
            });
            await commands["eosllm.runPrompt"]();
            assert.strictEqual(spawned.length, 1, "the CLI was not started");
            await spawned[0];
        } finally {
            console.log = origLog;
            console.error = origErr;
        }
        return lines.join("").split("\n").filter((l) => l.startsWith("[done:"));
    } finally {
        fs.rmSync(dir, { recursive: true, force: true });
    }
}

const skip = process.platform === "win32"
    ? "the fake CLI is a script with a shebang line" : false;

test("a failed run that prints its terminator is done once", { skip }, async () => {
    const done = await runPrompt(
        '{"t":"Hi","i":0}\n' +
        '{"done":true,"reason":"error","n_tokens":1,"ms":3,"tok_per_s":0.3,' +
        '"detail":"step: context full"}\n', 1);
    assert.deepStrictEqual(done, ["[done: error, 1 tokens]"]);
});

test("a run that fails to open its model is done once", { skip }, async () => {
    const done = await runPrompt(
        '{"done":true,"reason":"error","n_tokens":0,"ms":0,"tok_per_s":0,' +
        '"detail":"model_open: format error"}\n', 1);
    assert.deepStrictEqual(done, ["[done: error, 0 tokens]"]);
});

test("a successful run is done once with its own reason", { skip }, async () => {
    const done = await runPrompt(
        '{"t":"a","i":0}\n{"t":"b","i":1}\n' +
        '{"done":true,"reason":"max","n_tokens":2,"ms":5,"tok_per_s":0.4}\n', 0);
    assert.deepStrictEqual(done, ["[done: max, 2 tokens]"]);
});

test("a non-zero exit with no terminator is still reported", { skip }, async () => {
    const done = await runPrompt('{"t":"a","i":0}\n', 3);
    assert.deepStrictEqual(done, ["[done: error, 0 tokens]"]);
});
