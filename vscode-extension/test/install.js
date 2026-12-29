// Runs scripts/postinstall.js with a stand-in for https.get.
"use strict";

const { spawnSync } = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");

const API = "https://api.github.com/repos/embeddedos-org/eosllm/releases?per_page=10";
const SUFFIX = {
    linux: process.arch === "arm64" ? "linux-aarch64" : "linux-x86_64",
    darwin: "macos-universal",
}[process.platform];

/** True where the script has a package and tar to unpack it with. */
exports.supported = SUFFIX !== undefined;
exports.API = API;

/** A release as in GitHub's API. */
exports.release = (tag, more = {}) => ({
    tag_name: tag, draft: false, prerelease: false,
    assets: [{ browser_download_url: `https://dl.test/${tag}-${SUFFIX}.tar.gz` }],
    ...more,
});

/**
 * `replies(url)` returns {status, location, json, tag}: a package for
 * `tag` contains bin/eosllm-cli with the tag as its text. Returns the exit
 * status, the output and the installed text (null if nothing).
 */
exports.install = function (replies, env = {}) {
    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "eosllm-install-"));
    try {
        const preload = path.join(tmp, "preload.js");
        fs.writeFileSync(preload, `
const { execFileSync } = require("child_process");
const { PassThrough } = require("stream");
const fs = require("fs");
const replies = ${replies.toString()};
let count = 0;
require("https").get = (url, _options, done) => {
    if (++count > 50) { console.error("more than 50 requests"); process.exit(9); }
    const r = replies(String(url));
    const res = new PassThrough();
    res.statusCode = r.status || 200;
    res.headers = r.location ? { location: r.location } : {};
    let body = r.json ? JSON.stringify(r.json) : "moved";
    if (r.tag) {
        const dir = ${JSON.stringify(tmp)} + "/pkg/" + r.tag;
        fs.mkdirSync(dir + "/x/bin", { recursive: true });
        fs.writeFileSync(dir + "/x/bin/eosllm-cli", r.tag);
        body = execFileSync("tar", ["czf", "-", "-C", dir, "x"]);
    }
    setImmediate(() => { done(res); res.end(body); });
    return { on() { return this; } };
};
`);
        const bin = path.join(tmp, "bin");
        const r = spawnSync(process.execPath, ["-r", preload,
            path.join(__dirname, "..", "scripts", "postinstall.js")], {
            env: { ...process.env, npm_command: "", EOSLLM_BIN_DIR: bin, ...env },
            encoding: "utf8",
        });
        const cli = path.join(bin, "eosllm-cli");
        return {
            status: r.status, output: r.stdout + r.stderr,
            installed: fs.existsSync(cli) ? fs.readFileSync(cli, "utf8") : null,
        };
    } finally {
        fs.rmSync(tmp, { recursive: true, force: true });
    }
};
