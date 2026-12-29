// Enter that confirms input-method text does not send the prompt.
import test from "node:test";
import assert from "node:assert";
import { openPopup } from "./harness.js";

test("Enter while composing", async () => {
    const page = await openPopup();
    const { prompt } = page.elements;
    const prompts = () => page.sent.filter((m) => m.kind === "generate").length;
    prompt.value = "hi";
    prompt.fire("keydown", { key: "Enter", isComposing: true });
    assert.strictEqual(prompts(), 0);
    prompt.fire("keydown", { key: "Enter", isComposing: false });
    assert.strictEqual(prompts(), 1);
});
