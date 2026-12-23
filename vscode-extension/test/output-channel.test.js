// Running several prompts uses one output channel.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("one channel for all prompts", async (t) => {
    const h = activate(t);
    for (let i = 0; i < 3; i++) {
        void h.commands["eosllm.runPrompt"]();
        await new Promise(setImmediate);
        h.procs[i].print({ done: true, reason: "eos", n_tokens: 0 });
    }
    assert.strictEqual(h.channels.length, 1);
    assert.strictEqual(h.channels[0].text.match(/> hello\n/g).length, 3);
});
