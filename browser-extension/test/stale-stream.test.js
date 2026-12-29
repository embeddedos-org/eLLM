// A replaced request must not end the reply of the new one.
import test from "node:test";
import assert from "node:assert";
import { openBackground, settle } from "./harness.js";

test("nothing is reported for a replaced request", async () => {
    const bg = openBackground();
    const first = await bg.generate("one");
    first.send("token", { t: "A", i: 1 });
    await settle();
    const second = await bg.generate("two");
    second.send("token", { t: "B", i: 2 });
    second.send("done", { reason: "eos", n_tokens: 1 });
    await settle();
    assert.ok(first.options.signal.aborted);
    assert.deepStrictEqual(bg.broadcasts.map((m) => m.t ?? m.reason),
        ["A", "B", "eos"]);
});

test("a cancelled request is reported", async () => {
    const bg = openBackground();
    const request = await bg.generate("one");
    request.send("token", { t: "A", i: 1 });
    await settle();
    bg.message({ kind: "cancel" });
    await settle();
    assert.deepStrictEqual(bg.broadcasts.map((m) => m.t ?? m.reason),
        ["A", "user"]);
});
