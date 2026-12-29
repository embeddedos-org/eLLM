// A generation started with "Run prompt" can be cancelled.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

async function start(t) {
    const h = activate(t);
    void h.commands["eosllm.runPrompt"]();
    await new Promise(setImmediate);
    assert.strictEqual(h.progress.length, 1);
    assert.strictEqual(h.progress[0].options.cancellable, true);
    return h;
}

test("cancel stops the process", async (t) => {
    const h = await start(t);
    h.procs[0].print({ t: "A", i: 1 });
    h.progress[0].cancel();
    assert.ok(h.procs[0].killed);
    await h.progress[0].result;
    assert.ok(h.channels[0].text.endsWith("A\n[done: user]\n"));
});

test("the notification closes when the generation ends", async (t) => {
    const h = await start(t);
    h.procs[0].print({ done: true, reason: "eos", n_tokens: 0 });
    await h.progress[0].result;
    assert.ok(!h.procs[0].killed);
});
