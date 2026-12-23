// Enter that confirms input-method text does not send the prompt.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { openPage } = require("./harness.js");

test("Enter while composing", () => {
    const page = openPage();
    const { prompt } = page.elements;
    prompt.value = "hi";
    prompt.fire("keydown", { key: "Enter", isComposing: true });
    assert.deepStrictEqual(page.sent, []);
    prompt.fire("keydown", { key: "Enter", isComposing: false });
    assert.deepStrictEqual(page.sent, [{ kind: "send", prompt: "hi" }]);
});
