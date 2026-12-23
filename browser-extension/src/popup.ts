/*
 * browser-extension/src/popup.ts
 *
 * Popup chat UI. Sends prompts to background.ts via
 * chrome.runtime.sendMessage; listens for "token" / "done" replies
 * and renders them inline.
 */

const log = document.getElementById("log")!;
const inp = document.getElementById("prompt") as HTMLInputElement;
const btn = document.getElementById("send")!;
const opt = document.getElementById("open-options")!;

let assistantSpan: HTMLSpanElement | null = null;

function append(node: Node): void {
    log.appendChild(node);
    log.scrollTop = log.scrollHeight;
}

function send(): void {
    const text = inp.value.trim();
    if (text.length === 0) { return; }
    inp.value = "";
    showPrompt(text);

    void chrome.runtime.sendMessage({
        kind: "generate", prompt: text, maxTokens: 256,
    });
}

/** Show the prompt and open an empty reply below it. */
function showPrompt(text: string): void {
    const u = document.createElement("div");
    u.className = "user";
    u.textContent = "› " + text;
    append(u);

    assistantSpan = document.createElement("span");
    const wrap = document.createElement("div");
    wrap.appendChild(assistantSpan);
    append(wrap);
}

function showDone(msg: {
    reason?: string; n_tokens?: number; detail?: string;
}): void {
    const m = document.createElement("div");
    m.className = "meta";
    m.textContent = "[done: " + (msg.reason ?? "?") + ", "
        + (msg.n_tokens ?? 0) + " tokens"
        + (msg.detail !== undefined ? " — " + msg.detail : "")
        + "]";
    append(m);
    assistantSpan = null;
}

btn.addEventListener("click", send);
inp.addEventListener("keydown", (e: KeyboardEvent) => {
    if (e.key === "Enter") { send(); }
});

opt.addEventListener("click", (e: MouseEvent) => {
    e.preventDefault();
    void chrome.runtime.openOptionsPage();
});

chrome.runtime.onMessage.addListener((msg: {
    kind: string; t?: string; reason?: string;
    n_tokens?: number; detail?: string;
}) => {
    if (msg.kind === "token" && assistantSpan !== null) {
        assistantSpan.appendChild(document.createTextNode(msg.t ?? ""));
        log.scrollTop = log.scrollHeight;
    } else if (msg.kind === "done") {
        showDone(msg);
    }
});

// Show the last exchange, which may still be running.
void chrome.runtime.sendMessage({ kind: "state" }).then((last?: {
    prompt: string; text: string;
    done?: { reason: string; n_tokens: number; detail?: string };
} | null) => {
    if (!last || log.textContent !== "") { return; }
    showPrompt(last.prompt);
    assistantSpan!.appendChild(document.createTextNode(last.text));
    if (last.done !== undefined) { showDone(last.done); }
});
