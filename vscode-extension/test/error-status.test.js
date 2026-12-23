// The status bar icon tells success from failure.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("status bar icon", (t) => {
    const h = activate(t);
    for (const [reason, icon] of [["eos", "$(check)"], ["max", "$(check)"],
        ["error", "$(error)"]]) {
        h.send("hi").print({ done: true, reason, n_tokens: 0 });
        assert.ok(h.status.text.startsWith(icon + " "), h.status.text);
    }
});
