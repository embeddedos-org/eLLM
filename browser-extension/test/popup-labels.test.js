// The pages have the names and roles that assistive technology needs.
import test from "node:test";
import assert from "node:assert";
import { openOptions, openPopup } from "./harness.js";

test("labels and roles", async () => {
    const { log, prompt } = (await openPopup()).elements;
    assert.strictEqual(prompt.attributes["aria-label"], "Prompt");
    assert.strictEqual(log.attributes.role, "log");
    assert.strictEqual(log.attributes["aria-label"], "Conversation");
    assert.strictEqual(log.attributes.tabindex, "0");
    const { status } = (await openOptions()).elements;
    assert.strictEqual(status.attributes.role, "status");
});
