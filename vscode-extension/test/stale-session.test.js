// Late output of a replaced generation must not reach the new reply.
"use strict";

const test = require("node:test");
const assert = require("node:assert");
const { activate } = require("./harness.js");

test("events of the first process are ignored", (t) => {
    const h = activate(t);
    const first = h.send("one");
    first.print({ t: "A", i: 1 });
    const second = h.send("two");
    assert.ok(first.killed);
    first.print({ t: "late", i: 2 });
    first.end(1);
    second.print({ t: "B", i: 3 });
    const replies = h.posted.filter((m) => ["token", "done"].includes(m.kind));
    assert.deepStrictEqual(replies, [
        { kind: "token", text: "A" }, { kind: "token", text: "B" },
    ]);
    // The second generation can still be replaced.
    h.send("three");
    assert.ok(second.killed);
});
