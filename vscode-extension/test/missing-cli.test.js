// A missing eosllm-cli gives instructions that work for an installed extension.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("the error says where to get the CLI", async (t) => {
    const h = activate(t, { bin: "none" });
    h.receive({ kind: "send", prompt: "hi" });
    await h.commands["eosllm.runPrompt"]();
    assert.strictEqual(h.errors.length, 2);
    assert.strictEqual(h.errors[0], h.errors[1]);
    assert.match(h.errors[0], /eosllm\.binDir/);
    assert.match(h.errors[0], /github\.com\/embeddedos-org\/eLLM\/releases/);
    assert.doesNotMatch(h.errors[0], /npm/);
});
