// npm install works when the engine cannot be downloaded.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { install } = require("./install.js");

const replies = {
    "server error": `() => ({ status: 503 })`,
    "no release": `() => ({ json: [] })`,
};

for (const [name, reply] of Object.entries(replies)) {
    test(name, () => {
        for (const npm_command of ["install", "ci"]) {
            const r = install(reply, { npm_command });
            assert.strictEqual(r.status, 0, r.output);
            assert.match(r.output, /eosllm\.binDir/);
        }
        for (const npm_command of ["", "run-script"]) {
            assert.strictEqual(install(reply, { npm_command }).status, 1);
        }
    });
}
