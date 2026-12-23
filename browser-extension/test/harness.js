// Runs the extension's scripts in plain node. TypeScript is transpiled in
// memory; chrome.*, fetch and the DOM are stand-ins. Needs the typescript
// devDependency.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import ts from "typescript";

const SRC = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "src");
const read = (name) => fs.readFileSync(path.join(SRC, name), "utf8");

function runScript(name, globals) {
    const js = ts.transpileModule(read(name), {
        compilerOptions: {
            module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020,
        },
    }).outputText;
    new Function(...Object.keys(globals), js)(...Object.values(globals));
}

/** Let pending promises and stream reads finish. */
export const settle = () => new Promise((resolve) => setTimeout(resolve, 20));

/**
 * Loads background.ts. `fetches` collects the requests; each has
 * respond(status, text) for a complete answer, or open() followed by
 * send(event, data) and close() for a stream.
 */
export function openBackground() {
    const bg = { broadcasts: [], fetches: [] };
    let listener;
    const chrome = {
        runtime: {
            onMessage: { addListener: (fn) => { listener = fn; } },
            onSuspend: { addListener: () => {} },
            sendMessage: async (m) => { bg.broadcasts.push(m); },
        },
        storage: { local: { get: async (defaults) => ({ ...defaults }) } },
    };
    const fetch = (url, options) => new Promise((resolve, reject) => {
        let stream;
        const encoder = new TextEncoder();
        const request = {
            url, options,
            respond: (status, text) => resolve(new Response(text, { status })),
            open: () => resolve(new Response(new ReadableStream({
                start(controller) { stream = controller; },
            }))),
            send: (event, data) => stream.enqueue(encoder.encode(
                `event: ${event}\ndata: ${JSON.stringify(data)}\n\n`)),
            close: () => stream.close(),
        };
        options.signal.addEventListener("abort", () => {
            const e = new DOMException("aborted", "AbortError");
            reject(e);
            stream?.error(e);
        });
        bg.fetches.push(request);
    });
    runScript("background.ts", { chrome, fetch, console: { log() {} } });
    /** Send a message as the popup does; returns the response. */
    bg.message = (m) => {
        let response;
        listener(m, {}, (r) => { response = r; });
        return response;
    };
    /** Start a generation; returns its request with the stream open. */
    bg.generate = async (prompt) => {
        bg.message({ kind: "generate", prompt, maxTokens: 8 });
        await settle();
        const request = bg.fetches[bg.fetches.length - 1];
        request.open();
        await settle();
        return request;
    };
    return bg;
}

class Element {
    constructor(attributes = {}) {
        this.attributes = attributes;
        this.children = [];
        this.listeners = {};
        this.value = attributes.value ?? "";
        this.own = "";
        this.hidden = "hidden" in attributes;
    }
    get textContent() {
        return this.own + this.children.map((c) => c.textContent).join("");
    }
    set textContent(s) { this.own = s; this.children = []; }
    appendChild(c) { this.children.push(c); return c; }
    addEventListener(type, fn) { this.listeners[type] = fn; }
    fire(type, event = {}) { return this.listeners[type]({ type, ...event }); }
}

function parse(name) {
    const elements = {};
    for (const [, tag] of read(name).matchAll(/<(\w+[^>]*\sid="[^>]*)>/g)) {
        const attributes = {};
        for (const [, key, value] of tag.matchAll(/\s([\w-]+)(?:="([^"]*)")?/g)) {
            attributes[key] = value ?? "";
        }
        elements[attributes.id] = new Element(attributes);
    }
    const document = {
        getElementById: (id) => elements[id],
        createElement: () => new Element(),
        createTextNode: (s) => ({ textContent: s }),
    };
    return { elements, document };
}

/** Opens the popup. `answer(message)` is the background's response. */
export async function openPopup(answer = () => undefined) {
    const { elements, document } = parse("popup.html");
    const page = { elements, sent: [] };
    const chrome = {
        runtime: {
            sendMessage: async (m) => { page.sent.push(m); return answer(m); },
            onMessage: { addListener: (fn) => { page.receive = fn; } },
            openOptionsPage: async () => {},
        },
    };
    runScript("popup.ts", { chrome, document });
    await settle();
    /** Type a prompt and press Send. */
    page.send = (text) => {
        elements.prompt.value = text;
        elements.send.fire("click");
    };
    return page;
}

/** Opens the settings page. `stored` receives what it saves. */
export async function openOptions() {
    const { elements, document } = parse("options.html");
    const page = { elements, stored: [] };
    const chrome = {
        storage: {
            local: {
                get: async (defaults) => ({ ...defaults }),
                set: async (v) => { page.stored.push(v); },
            },
        },
    };
    const script = read("options.html").match(
        /<script type="module">([\s\S]*)<\/script>/)[1];
    new Function("chrome", "document", "setTimeout", script)(
        chrome, document, () => {});
    await settle();
    return page;
}
