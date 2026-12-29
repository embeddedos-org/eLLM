"""
tests/functional/engine_harness.py - drive the real eosllm binaries.

Shared by the functional tests that run eosllm-cli, eosllm-convert and
eosllm-server. Standard library only. A test is skipped when the binary it
needs has not been built (`make tools`).
"""
import contextlib
import json
import os
import socket
import struct
import subprocess
import time
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

U32, F32, BOOL, STRING, ARRAY = 4, 6, 7, 8, 9


def tool(name):
    """Path of a built tool; skips the calling test when it is missing."""
    path = os.path.join(ROOT, "tools", name, name)
    if not os.path.exists(path):
        raise unittest.SkipTest("%s is not built (run `make tools`)" % name)
    return path


def run(name, *args, **kw):
    """Run a tool; returns CompletedProcess with bytes stdout and stderr."""
    return subprocess.run([tool(name)] + list(args), stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, timeout=60, **kw)


def _lstr(s):
    b = s if isinstance(s, bytes) else s.encode()
    return struct.pack("<Q", len(b)) + b


def default_tokens():
    """<s>, </s>, then "a".."n": 16 tokens."""
    return ["<s>", "</s>"] + [chr(c) for c in range(ord("a"), ord("a") + 14)]


def write_model(path, tokens=None, chain=None, n_ctx=16, eos=1, arch="llama",
                extra=()):
    """Write a one-layer F32 GGUF whose greedy output is a fixed chain.

    chain maps a token id to the id generated after it; the default is
    "a" -> "b" -> "</s>". Every layer weight is zero, so the hidden state is
    the token embedding, and each chain entry gets its own dimension.
    extra is a list of (key, type, value) metadata entries.
    """
    tokens = list(tokens or default_tokens())
    chain = chain or {2: 3, 3: 1}
    n_vocab, n_embd = len(tokens), max(4, 2 * ((len(chain) + 1) // 2))
    # Realistic proportions: a vocabulary larger than the width and context.
    tokens += ["<pad%d>" % i for i in range(n_ctx + 4 * n_embd - n_vocab)]
    n_vocab = len(tokens)
    kvs = [("general.architecture", STRING, arch),
           ("general.alignment", U32, 32),
           (arch + ".embedding_length", U32, n_embd),
           (arch + ".block_count", U32, 1),
           (arch + ".attention.head_count", U32, 1),
           (arch + ".feed_forward_length", U32, n_embd),
           (arch + ".context_length", U32, n_ctx),
           ("tokenizer.ggml.model", STRING, "llama"),
           ("tokenizer.ggml.tokens", ARRAY, tokens),
           ("tokenizer.ggml.bos_token_id", U32, 0)]
    if eos is not None:
        kvs.append(("tokenizer.ggml.eos_token_id", U32, eos))
    kvs += list(extra)

    embd = [[0.0] * n_embd for _ in range(n_vocab)]
    out = [[0.0] * n_embd for _ in range(n_vocab)]
    for dim, (src, dst) in enumerate(chain.items()):
        embd[src][dim] = 1.0
        out[dst][dim] = 1.0
    flat = lambda rows: [x for row in rows for x in row]
    ones, zeros = [1.0] * n_embd, [0.0] * (n_embd * n_embd)
    square = [n_embd, n_embd]
    tensors = [("token_embd.weight", [n_embd, n_vocab], flat(embd)),
               ("output_norm.weight", [n_embd], ones),
               ("output.weight", [n_embd, n_vocab], flat(out)),
               ("blk.0.attn_norm.weight", [n_embd], ones),
               ("blk.0.ffn_norm.weight", [n_embd], ones)]
    tensors += [("blk.0.%s.weight" % n, square, zeros)
                for n in ("attn_q", "attn_k", "attn_v", "attn_output",
                          "ffn_gate", "ffn_up", "ffn_down")]

    head = bytearray(struct.pack("<IIQQ", 0x46554747, 3, len(tensors), len(kvs)))
    for key, typ, val in kvs:
        head += _lstr(key) + struct.pack("<I", typ)
        if typ == U32:
            head += struct.pack("<I", val)
        elif typ == F32:
            head += struct.pack("<f", val)
        elif typ == BOOL:
            head += struct.pack("<B", val)
        elif typ == STRING:
            head += _lstr(val)
        elif val and isinstance(val[0], int):
            head += struct.pack("<IQ", U32, len(val))
            head += struct.pack("<%dI" % len(val), *val)
        else:
            head += struct.pack("<IQ", STRING, len(val))
            head += b"".join(_lstr(s) for s in val)
    data = bytearray()
    for name, dims, vals in tensors:
        data += b"\0" * (-len(data) % 32)
        head += _lstr(name) + struct.pack("<I", len(dims))
        head += b"".join(struct.pack("<Q", d) for d in dims)
        head += struct.pack("<IQ", 0, len(data))
        data += struct.pack("<%df" % len(vals), *vals)
    head += b"\0" * (-len(head) % 32)
    with open(path, "wb") as f:
        f.write(bytes(head + data))
    return path


def free_port():
    with contextlib.closing(socket.socket()) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Server:
    """A running eosllm-server on a free loopback port."""

    def __init__(self, *args):
        self.port = free_port()
        self.proc = subprocess.Popen(
            [tool("eosllm-server"), "--port", str(self.port)] + list(args),
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", self.port), 1).close()
                return
            except OSError:
                time.sleep(0.05)
        self.close()
        raise RuntimeError("eosllm-server did not start")

    def close(self):
        self.proc.kill()
        self.proc.wait()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def raw(self, data):
        """Send bytes, return the whole response."""
        with socket.create_connection(("127.0.0.1", self.port), 10) as s:
            s.sendall(data)
            out = b""
            while True:
                chunk = s.recv(65536)
                if not chunk:
                    return out
                out += chunk

    def request(self, method, path, body=None, headers=()):
        """Returns (status, headers dict with lower-case names, body bytes)."""
        lines = ["%s %s HTTP/1.1" % (method, path), "Host: localhost"]
        lines += list(headers)
        if body is not None:
            lines.append("Content-Length: %d" % len(body))
        data = "\r\n".join(lines).encode() + b"\r\n\r\n" + (body or b"")
        head, _, payload = self.raw(data).partition(b"\r\n\r\n")
        first, *rest = head.decode("latin-1").split("\r\n")
        hdrs = dict((k.lower(), v.strip())
                    for k, _, v in (line.partition(":") for line in rest))
        return int(first.split()[1]), hdrs, payload

    def generate(self, body):
        """POST /generate. Returns (status, [(event, data bytes), ...])."""
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        status, _, payload = self.request("POST", "/generate", body)
        events = []
        for block in payload.split(b"\n\n"):
            if block.startswith(b"event: "):
                event, _, data = block.partition(b"\ndata: ")
                events.append((event[7:].decode(), data))
        return status, events
