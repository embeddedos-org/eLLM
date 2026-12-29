// No eosllm-cli process outlives the extension.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("deactivate stops what is running", async (t) => {
    const h = activate(t);
    const finished = h.send("finished");
    finished.print({ done: true, reason: "eos", n_tokens: 0 });
    finished.end(0);
    h.send("running");
    void h.commands["eosllm.runPrompt"]();
    await new Promise(setImmediate);
    h.extension.deactivate();
    assert.deepStrictEqual(h.procs.map((p) => p.killed), [false, true, true]);
});
