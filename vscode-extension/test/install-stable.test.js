// The engine download prefers stable releases.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { API, install, release, supported } = require("./install.js");

const skip = !supported && "no package for this platform";
const pre = (tag) => release(tag, { prerelease: true });

function installed(releases) {
    const r = install(`(url) => url === ${JSON.stringify(API)}
        ? { json: ${JSON.stringify(releases)} }
        : { tag: url.match(/(v[^/]*)-(linux|macos)/)[1] }`);
    assert.strictEqual(r.status, 0, r.output);
    return r.installed;
}

test("a stable release wins over a newer pre-release", { skip }, () => {
    assert.strictEqual(installed([
        release("vscode-v9.0.0"), release("v3.0.0", { draft: true }),
        pre("v2.0.0-rc1"), release("v1.9.0"), release("v1.8.0"),
    ]), "v1.9.0");
});

test("only pre-releases", { skip }, () => {
    assert.strictEqual(installed([pre("v0.2.0-rc2"), pre("v0.2.0-rc1")]),
        "v0.2.0-rc2");
});
