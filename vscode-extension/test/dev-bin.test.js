// eosllm-cli is found in every folder where it can be installed.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

for (const bin of ["setting", "storage", "extension"]) {
    test(`eosllm-cli in: ${bin}`, (t) => {
        const h = activate(t, { bin });
        const proc = h.send("hi");
        assert.deepStrictEqual(h.errors, []);
        assert.strictEqual(proc.file, h.cliPath);
    });
}
