// A reopened popup shows the reply so far and continues it.
import test from "node:test";
import assert from "node:assert";
import { openBackground, openPopup, settle } from "./harness.js";

test("reopen during and after a reply", async () => {
    const bg = openBackground();
    const open = async () => {
        const page = await openPopup(bg.message);
        return { page, text: () => page.elements.log.textContent };
    };
    assert.strictEqual((await open()).text(), "");

    const request = await bg.generate("hi");
    request.send("token", { t: "A", i: 1 });
    request.send("token", { t: "B", i: 2 });
    await settle();
    const during = await open();
    assert.strictEqual(during.text(), "› hiAB");
    during.page.receive({ kind: "token", t: "C", i: 3 });
    assert.strictEqual(during.text(), "› hiABC");

    request.send("done", { reason: "eos", n_tokens: 2 });
    await settle();
    assert.strictEqual((await open()).text(), "› hiAB[done: eos, 2 tokens]");
});

test("a new prompt starts over", async () => {
    const bg = openBackground();
    const first = await bg.generate("one");
    first.send("token", { t: "A", i: 1 });
    first.send("done", { reason: "eos", n_tokens: 1 });
    await settle();
    await bg.generate("two");
    const page = await openPopup(bg.message);
    assert.strictEqual(page.elements.log.textContent, "› two");
});
