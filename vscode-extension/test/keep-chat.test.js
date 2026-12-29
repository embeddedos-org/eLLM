// The chat page must survive while its view is hidden.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("the chat view keeps its page when hidden", (t) => {
    const h = activate(t);
    assert.deepStrictEqual(h.viewOptions,
        { webviewOptions: { retainContextWhenHidden: true } });
});
