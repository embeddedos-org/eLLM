// The Stop button cancels the running reply.
import test from "node:test";
import assert from "node:assert";
import { openPopup } from "./harness.js";

test("stop", async () => {
    const page = await openPopup();
    const { stop } = page.elements;
    assert.ok(stop.hidden);
    page.send("hi");
    assert.ok(!stop.hidden);
    stop.fire("click");
    assert.deepStrictEqual(page.sent[page.sent.length - 1], { kind: "cancel" });
    page.receive({ kind: "done", reason: "user", n_tokens: 0 });
    assert.ok(stop.hidden);
});
