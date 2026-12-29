// The chat has the names and roles that assistive technology needs.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { openPage } = require("./harness.js");

test("labels and roles", () => {
    const { log, prompt } = openPage().elements;
    assert.strictEqual(prompt.attributes["aria-label"], "Prompt");
    assert.strictEqual(log.attributes.role, "log");
    assert.strictEqual(log.attributes["aria-label"], "Conversation");
    assert.strictEqual(log.attributes.tabindex, "0");
});
