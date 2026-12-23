"""
GPT-2 style vocabularies store bytes as printable characters.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import ARRAY, Model, engine_records


def byte_chars():
    """GPT-2's bytes_to_unicode()."""
    keep = [*range(33, 127), *range(161, 173), *range(174, 256)]
    table = {b: chr(b) for b in keep}
    for b in range(256):
        if b not in table:
            table[b] = chr(256 + len(table) - len(keep))
    return table


class Gpt2Tokenizer(unittest.TestCase):
    def setUp(self):
        self.chars = byte_chars()
        text = lambda s: "".join(self.chars[b] for b in s.encode())
        self.tokens = (["<s>", "</s>", "<|x y|>"]
                       + [self.chars[b] for b in range(256)]
                       + [text(" t"), text("he"), text(" the"), text("\u20ac")])
        self.merges = ["%s %s" % tuple(map(text, pair)) for pair in
                       ((" ", "t"), ("h", "e"), (" t", "he"))]
        self.model = Model(seed=2, tokens=self.tokens)

    def run_model(self, prompt, n=25):
        types = [3, 3, 4] + [1] * (len(self.model.tokens) - 3)
        with tempfile.TemporaryDirectory() as tmp:
            path = self.model.write(
                os.path.join(tmp, "m.gguf"), tokenizer="gpt2",
                extra=[("tokenizer.ggml.merges", ARRAY, self.merges),
                       ("tokenizer.ggml.token_type", ARRAY, types)])
            return engine_records(path, prompt, n)

    def expected_bytes(self, i):
        if i < 3:
            return self.model.tokens[i].encode()
        back = {c: b for b, c in self.chars.items()}
        return bytes(back[c] for c in self.model.tokens[i])

    def test_encode(self):
        byte = lambda b: 3 + b
        for prompt, ids in (
                (" the\n", [3 + 256 + 2, byte(10)]),
                ("a the<|x y|> ", [byte(97), 3 + 256 + 2, 2, byte(32)]),
                ("\u00e9", [byte(0xC3), byte(0xA9)])):
            with self.subTest(prompt=prompt):
                r, records = self.run_model(prompt)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual([x["i"] for x in records[:-1]],
                                 self.model.generate(ids, 25))

    def test_decode(self):
        # Make every logit but one tie at zero, so one token is generated.
        for i in (2, 3 + 32, 3 + 10, 3 + 97, 3 + 256 + 2, 3 + 256 + 3):
            with self.subTest(token=self.model.tokens[i]):
                w = [0.0] * len(self.model.w["output.weight"])
                x = self.model.w["output_norm.weight"]
                self.model.w["output_norm.weight"] = [1.0] * len(x)
                w[i * 16:i * 16 + 16] = [1.0] * 16
                w[1 * 16:1 * 16 + 16] = [-1.0] * 16
                self.model.w["output.weight"] = w
                self.model.w["token_embd.weight"] = [100.0] * len(
                    self.model.w["token_embd.weight"])
                _, records = self.run_model("a", 1)
                self.assertEqual(records[0]["i"], i)
                self.assertEqual(records[0]["t"].encode(),
                                 self.expected_bytes(i))


if __name__ == "__main__":
    unittest.main()
