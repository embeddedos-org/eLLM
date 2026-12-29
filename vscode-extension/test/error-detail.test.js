// The reason of a failed generation is shown to the user.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate, openPage } = require("./harness.js");

const FAILED = {
    done: true, reason: "error", n_tokens: 0, ms: 0, tok_per_s: 0,
    detail: "model_open: malformed model file",
};
const EXPECTED = "[done: error, 0 tokens: model_open: malformed model file]";

test("in the chat", (t) => {
    const h = activate(t);
    h.send("hi").print(FAILED);
    const page = openPage();
    page.send("hi");
    h.posted.forEach((message) => page.receive(message));
    assert.ok(page.elements.log.textContent.endsWith(EXPECTED));
});

test("in the output channel", async (t) => {
    const h = activate(t);
    void h.commands["eosllm.runPrompt"]();
    await new Promise(setImmediate);
    h.procs[0].print(FAILED);
    assert.ok(h.channels[0].text.includes(EXPECTED + "\n"));
});

test("no detail for a normal end", () => {
    const page = openPage();
    page.receive({ kind: "done", reason: "eos", n_tokens: 3 });
    assert.strictEqual(page.elements.log.textContent, "[done: eos, 3 tokens]");
});
