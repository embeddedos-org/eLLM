// A stream without a done event is an error.
import test from "node:test";
import assert from "node:assert";
import { openBackground, settle } from "./harness.js";

test("connection closed early", async () => {
    const bg = openBackground();
    const request = await bg.generate("hi");
    request.send("token", { t: "A", i: 1 });
    request.close();
    await settle();
    const { reason, n_tokens, detail } = bg.broadcasts[1];
    assert.deepStrictEqual([reason, n_tokens], ["error", 1]);
    assert.match(detail, /connection closed/);
});
