// A rejected request shows the reason that the server gives.
import test from "node:test";
import assert from "node:assert";
import { openBackground, settle } from "./harness.js";

async function detail(status, text) {
    const bg = openBackground();
    bg.message({ kind: "generate", prompt: "hi", maxTokens: 8 });
    await settle();
    bg.fetches[0].respond(status, text);
    await settle();
    assert.strictEqual(bg.broadcasts.length, 1);
    assert.strictEqual(bg.broadcasts[0].reason, "error");
    return bg.broadcasts[0].detail;
}

test("message of the server", async () => {
    assert.strictEqual(await detail(400, "missing\n  prompt\n"),
        "http 400: missing prompt");
    assert.strictEqual(await detail(500, ""), "http 500");
    assert.strictEqual(await detail(500, "x".repeat(1000)),
        "http 500: " + "x".repeat(200));
});
