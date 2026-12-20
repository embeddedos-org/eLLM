// Checks that every file the extension reads from its install folder at
// runtime is kept in the packaged .vsix by .vscodeignore.
//
// vsce drops a file when any .vscodeignore pattern matches it, unless a
// "!" pattern matches it too. Patterns are minimatch globs with dot: true,
// matched against the path relative to the extension folder. The patterns
// this folder uses only need "**", "*" and "?", which this file supports.
"use strict";

const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

const ROOT = path.join(__dirname, "..");

function globToRegExp(glob) {
    let re = "";
    for (let i = 0; i < glob.length; i++) {
        const c = glob[i];
        if (c === "*" && glob[i + 1] === "*") {
            const atStart = i === 0 || glob[i - 1] === "/";
            const atEnd = i + 2 === glob.length || glob[i + 2] === "/";
            if (atStart && atEnd) {
                if (glob[i + 2] === "/") {
                    re += "(?:.*/)?"; // "**/" matches zero or more folders
                    i += 2;
                } else {
                    re += ".*"; // trailing "**" matches everything below
                    i += 1;
                }
                continue;
            }
            re += "[^/]*";
            i += 1;
        } else if (c === "*") {
            re += "[^/]*";
        } else if (c === "?") {
            re += "[^/]";
        } else {
            re += c.replace(/[.+^${}()|[\]\\]/g, "\\$&");
        }
    }
    return new RegExp("^" + re + "$");
}

function readIgnore() {
    const lines = fs.readFileSync(path.join(ROOT, ".vscodeignore"), "utf8")
        .split(/\r?\n/)
        .map((s) => s.trim())
        .filter((s) => s !== "" && !s.startsWith("#"));
    const ignore = lines.filter((s) => !s.startsWith("!")).map(globToRegExp);
    const keep = lines.filter((s) => s.startsWith("!"))
        .map((s) => globToRegExp(s.slice(1)));
    return (rel) => !ignore.some((r) => r.test(rel)) || keep.some((r) => r.test(rel));
}

// Files the compiled extension opens below ctx.extensionPath, taken from
// the path.join(this.ctx.extensionPath, "a", "b", ...) calls in the source.
function runtimeFiles() {
    const src = fs.readFileSync(path.join(ROOT, "src", "extension.ts"), "utf8");
    const files = [];
    const call = /path\.join\(\s*this\.ctx\.extensionPath\s*,([^)]*)\)/g;
    let m;
    while ((m = call.exec(src)) !== null) {
        const parts = m[1].split(",").map((s) => s.trim()).filter((s) => s !== "");
        if (parts.every((s) => /^"[^"]*"$/.test(s))) {
            files.push(parts.map((s) => s.slice(1, -1)).join("/"));
        }
    }
    return files;
}

test("the matcher follows .vscodeignore for the usual files", () => {
    const packaged = readIgnore();
    const main = JSON.parse(
        fs.readFileSync(path.join(ROOT, "package.json"), "utf8")).main;
    assert.equal(packaged(path.posix.normalize(main)), true);
    assert.equal(packaged("package.json"), true);
    assert.equal(packaged("src/extension.ts"), false);
    assert.equal(packaged("out/extension.js.map"), false);
    assert.equal(packaged("node_modules/typescript/package.json"), false);
});

test("files read at runtime are packaged", () => {
    const files = runtimeFiles();
    assert.ok(files.includes("src/webview/chat.html"),
        `expected src/webview/chat.html among ${JSON.stringify(files)}`);
    const packaged = readIgnore();
    for (const rel of files) {
        assert.ok(fs.existsSync(path.join(ROOT, ...rel.split("/"))),
            `${rel} is read at runtime but is not in the repository`);
        assert.equal(packaged(rel), true,
            `${rel} is read at runtime but .vscodeignore leaves it out of the .vsix`);
    }
});
