"""
tests/functional/decoder_reference.py - a small independent Llama decoder.

Writes tiny GGUF models with random weights and computes, in plain Python,
the token ids that greedy decoding must produce for them. Tests compare the
engine against this instead of against itself. Standard library only.
"""
import json
import math
import random
import struct

from tests.functional.engine_harness import run

U32, F32, BOOL, STRING, ARRAY = 4, 6, 7, 8, 9
DT_F32, DT_Q8_0 = 0, 8


def _lstr(s):
    b = s.encode()
    return struct.pack("<Q", len(b)) + b


def write_gguf(path, kvs, tensors):
    """kvs: [(key, type, value)]; tensors: {name: (dims, dtype, bytes)}."""
    head = bytearray(struct.pack("<IIQQ", 0x46554747, 3, len(tensors), len(kvs)))
    for key, typ, val in kvs:
        head += _lstr(key) + struct.pack("<I", typ)
        if typ == STRING:
            head += _lstr(val)
        elif typ == ARRAY and val and isinstance(val[0], int):
            head += struct.pack("<IQ%dI" % len(val), U32, len(val), *val)
        elif typ == ARRAY:
            head += struct.pack("<IQ", STRING, len(val))
            head += b"".join(_lstr(s) for s in val)
        else:
            head += struct.pack({U32: "<I", F32: "<f", BOOL: "<B"}[typ], val)
    data = bytearray()
    for name, (dims, dtype, raw) in tensors.items():
        data += b"\0" * (-len(data) % 32)
        head += _lstr(name) + struct.pack("<I", len(dims))
        head += struct.pack("<%dQ" % len(dims), *dims)
        head += struct.pack("<IQ", dtype, len(data))
        data += raw
    head += b"\0" * (-len(head) % 32)
    with open(path, "wb") as f:
        f.write(bytes(head + data))
    return path


def q8_0(values):
    """Quantize to q8_0. Returns (bytes, the values they stand for)."""
    raw, back = b"", []
    for i in range(0, len(values), 32):
        block = values[i:i + 32]
        half = struct.pack("<e", max(map(abs, block)) / 127)
        scale = struct.unpack("<e", half)[0]
        ints = [max(-127, min(127, round(v / scale))) for v in block]
        raw += half + struct.pack("<32b", *ints)
        back += [n * scale for n in ints]
    return raw, back


class Model:
    """A random Llama-class model with grouped-query attention."""

    def __init__(self, arch="llama", seed=1, n_embd=16, n_head=2, n_kv=1,
                 n_layer=2, n_ff=64, n_ctx=48, tokens=None, bias=False):
        self.arch, self.n_embd, self.n_head = arch, n_embd, n_head
        self.n_kv, self.n_layer, self.n_ff = n_kv, n_layer, n_ff
        self.n_ctx, self.hd = n_ctx, n_embd // n_head
        self.tokens = list(tokens or ["<s>", "</s>"] + [
            chr(c) for c in range(ord("a"), ord("z") + 1)])
        self.tokens += ["<pad%d>" % i for i in range(160 - len(self.tokens))]
        self.kvs, self.raw = [], {}
        rng = random.Random(seed)

        def tensor(*dims, scale=1.0):
            n = math.prod(dims)
            vals = [rng.gauss(0, scale) for _ in range(n)]
            return list(struct.unpack("<%df" % n, struct.pack("<%df" % n, *vals)))

        kv_dim, w = n_kv * self.hd, {}
        self.dims = {"token_embd.weight": (n_embd, len(self.tokens)),
                     "output.weight": (n_embd, len(self.tokens)),
                     "output_norm.weight": (n_embd,)}
        for i in range(n_layer):
            for name, dims in (
                    ("attn_norm", (n_embd,)), ("ffn_norm", (n_embd,)),
                    ("attn_q", (n_embd, n_embd)), ("attn_k", (n_embd, kv_dim)),
                    ("attn_v", (n_embd, kv_dim)),
                    ("attn_output", (n_embd, n_embd)),
                    ("ffn_gate", (n_embd, n_ff)), ("ffn_up", (n_embd, n_ff)),
                    ("ffn_down", (n_ff, n_embd))):
                self.dims["blk.%d.%s.weight" % (i, name)] = dims
                if bias and name in ("attn_q", "attn_k", "attn_v"):
                    self.dims["blk.%d.%s.bias" % (i, name)] = dims[1:]
        for name, dims in self.dims.items():
            w[name] = tensor(*dims, scale=1.0 if len(dims) == 1 else 0.5)
        self.w = w

    def write(self, path, tokenizer="llama", extra=()):
        a = self.arch
        kvs = [("general.architecture", STRING, a),
               (a + ".embedding_length", U32, self.n_embd),
               (a + ".block_count", U32, self.n_layer),
               (a + ".attention.head_count", U32, self.n_head),
               (a + ".attention.head_count_kv", U32, self.n_kv),
               (a + ".feed_forward_length", U32, self.n_ff),
               (a + ".context_length", U32, self.n_ctx),
               ("tokenizer.ggml.model", STRING, tokenizer),
               ("tokenizer.ggml.tokens", ARRAY, self.tokens),
               ("tokenizer.ggml.bos_token_id", U32, 0)] + list(extra)
        tensors = {}
        for name, dims in self.dims.items():
            vals = self.w[name]
            tensors[name] = self.raw.get(name) or (
                dims, DT_F32, struct.pack("<%df" % len(vals), *vals))
        return write_gguf(path, kvs, tensors)

    def quantize(self, name):
        """Store a tensor as q8_0; the reference uses the rounded values."""
        raw, self.w[name] = q8_0(self.w[name])
        self.raw[name] = (self.dims[name], DT_Q8_0, raw)

    # -- reference decoder ---------------------------------------------------

    def _mul(self, name, x):
        w, n = self.w[name + ".weight"], len(x)
        y = [sum(map(float.__mul__, w[o * n:o * n + n], x))
             for o in range(len(w) // n)]
        b = self.w.get(name + ".bias")
        return [p + q for p, q in zip(y, b)] if b else y

    def _norm(self, name, x):
        r = 1 / math.sqrt(sum(v * v for v in x) / len(x) + 1e-5)
        return [v * r * g for v, g in zip(x, self.w[name + ".weight"])]

    def _rope(self, x, pos):
        """Llama rotates neighbours; Qwen2 rotates the two halves."""
        hd, y = self.hd, list(x)
        for h in range(0, len(x), hd):
            for i in range(hd // 2):
                a, b = ((h + i, h + i + hd // 2) if self.arch == "qwen2"
                        else (h + 2 * i, h + 2 * i + 1))
                t = pos * 10000.0 ** (-2.0 * i / hd)
                y[a] = x[a] * math.cos(t) - x[b] * math.sin(t)
                y[b] = x[a] * math.sin(t) + x[b] * math.cos(t)
        return y

    def generate(self, prompt, n):
        """The n token ids that follow the prompt ids."""
        hd, cache = self.hd, [([], []) for _ in range(self.n_layer)]
        ids, out = list(prompt), []
        for pos in range(len(prompt) + n - 1):
            e = ids[pos] * self.n_embd
            x = self.w["token_embd.weight"][e:e + self.n_embd]
            for layer, (keys, vals) in enumerate(cache):
                blk = "blk.%d." % layer
                xn = self._norm(blk + "attn_norm", x)
                q = self._rope(self._mul(blk + "attn_q", xn), pos)
                keys.append(self._rope(self._mul(blk + "attn_k", xn), pos))
                vals.append(self._mul(blk + "attn_v", xn))
                att = []
                for h in range(self.n_head):
                    k0, qh = h * self.n_kv // self.n_head * hd, q[h * hd:h * hd + hd]
                    s = [sum(map(float.__mul__, qh, k[k0:k0 + hd])) / math.sqrt(hd)
                         for k in keys]
                    p = [math.exp(v - max(s)) for v in s]
                    att += [sum(pi * v[k0 + i] for pi, v in zip(p, vals)) / sum(p)
                            for i in range(hd)]
                x = [a + b for a, b in zip(x, self._mul(blk + "attn_output", att))]
                xn = self._norm(blk + "ffn_norm", x)
                up = self._mul(blk + "ffn_up", xn)
                ff = [g / (1 + math.exp(-g)) * u
                      for g, u in zip(self._mul(blk + "ffn_gate", xn), up)]
                x = [a + b for a, b in zip(x, self._mul(blk + "ffn_down", ff))]
            if pos >= len(prompt) - 1:
                logits = self._mul("output", self._norm("output_norm", x))
                best = max(range(len(logits)),
                           key=lambda i: (logits[i] == logits[i], logits[i]))
                ids.append(best)
                out.append(best)
        return out


def engine_records(path, prompt, n):
    """Run eosllm-cli; returns (CompletedProcess, its JSONL records)."""
    r = run("eosllm-cli", "--model", path, "--prompt", prompt, "--n", str(n),
            "--stream-jsonl")
    return r, [json.loads(line) for line in
               r.stdout.decode(errors="replace").splitlines()]
