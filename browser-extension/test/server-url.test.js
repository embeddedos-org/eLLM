// The settings page saves only addresses that fetch() accepts.
import test from "node:test";
import assert from "node:assert";
import { openOptions } from "./harness.js";

async function save(value) {
    const page = await openOptions();
    const field = page.elements.serverUrl;
    field.setCustomValidity = (m) => { field.message = m; };
    field.reportValidity = () => field.message === "";
    field.value = value;
    await page.elements.save.fire("click");
    return page.stored[0]?.serverUrl;
}

test("server address", async () => {
    for (const ok of ["http://127.0.0.1:7878", "https://llm.example/x"]) {
        assert.strictEqual(await save(ok), ok);
    }
    assert.strictEqual(await save("  "), "http://127.0.0.1:7777");
    for (const bad of ["127.0.0.1:7878", "localhost:7777", "ftp://x", "http://"]) {
        assert.strictEqual(await save(bad), undefined, bad);
    }
});
