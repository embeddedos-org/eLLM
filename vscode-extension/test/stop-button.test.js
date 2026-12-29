// The Stop button ends the running reply.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate, openPage } = require("./harness.js");

test("stop ends the process and the reply", (t) => {
    const h = activate(t);
    const proc = h.send("hi");
    proc.print({ t: "A", i: 1 });
    h.receive({ kind: "stop" });
    assert.ok(proc.killed);
    proc.print({ t: "late", i: 2 });
    assert.deepStrictEqual(h.posted.map((m) => [m.kind, m.reason, m.n_tokens]), [
        ["started", undefined, undefined], ["token", undefined, undefined],
        ["done", "user", 1],
    ]);
    assert.match(h.status.text, /user, 1 tok/);
    h.receive({ kind: "stop" });    // nothing running: no effect
    assert.strictEqual(h.posted.length, 3);
});

test("the button is visible only while a reply is running", () => {
    const page = openPage();
    const { stop } = page.elements;
    assert.ok(stop.hidden);
    page.send("hi");
    assert.ok(stop.hidden);         // not started yet
    page.receive({ kind: "started" });
    assert.ok(!stop.hidden);
    stop.fire("click");
    assert.deepStrictEqual(page.sent[1], { kind: "stop" });
    page.receive({ kind: "done", reason: "user", n_tokens: 1 });
    assert.ok(stop.hidden);
});
