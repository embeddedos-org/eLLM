// The engine download follows redirects, but not forever.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { API, install, release, supported } = require("./install.js");

const skip = !supported && "no package for this platform";

for (const status of [301, 302, 303, 307, 308]) {
    test(`redirect ${status}`, { skip }, () => {
        const r = install(`(url) => {
            if (url === ${JSON.stringify(API)})
                return { status: ${status}, location: "/moved" };
            if (url === "https://api.github.com/moved")
                return { json: ${JSON.stringify([release("v1.0.0")])} };
            return { tag: "v1.0.0" };
        }`);
        assert.strictEqual(r.installed, "v1.0.0", r.output);
    });
}

test("redirect loop", { skip }, () => {
    const r = install(`(url) => ({ status: 302, location: url })`);
    assert.strictEqual(r.status, 1);
    assert.match(r.output, /too many redirects/);
});
