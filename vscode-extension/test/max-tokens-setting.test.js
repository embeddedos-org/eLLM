// eosllm.maxTokens allows only what eosllm-cli accepts.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { contributes } = require("../package.json");

test("schema of eosllm.maxTokens", () => {
    const s = contributes.configuration.properties["eosllm.maxTokens"];
    assert.strictEqual(s.type, "integer");
    assert.strictEqual(s.minimum, 1);
    assert.ok(Number.isInteger(s.default) && s.default >= s.minimum);
});
