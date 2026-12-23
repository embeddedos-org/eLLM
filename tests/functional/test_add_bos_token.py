"""
The BOS token is added once when the model asks for it.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import BOOL, Model, engine_records, run


class AddBosToken(unittest.TestCase):
    def check(self, add_bos, prompt, expected_ids, convert=False):
        m = Model(seed=5)
        extra = [] if add_bos is None else [
            ("tokenizer.ggml.add_bos_token", BOOL, add_bos)]
        with tempfile.TemporaryDirectory() as tmp:
            path = m.write(os.path.join(tmp, "m.gguf"), extra=extra)
            if convert:
                out = os.path.join(tmp, "m.eosm")
                r = run("eosllm-convert", "from-gguf", path, "-o", out)
                self.assertEqual(r.returncode, 0, r.stderr)
                path = out
            r, records = engine_records(path, prompt, 15)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([x["i"] for x in records[:-1]],
                         m.generate(expected_ids, 15))

    def test_added(self):
        self.check(True, "ab", [0, 2, 3])
        self.check(True, "ab", [0, 2, 3], convert=True)

    def test_not_added_twice(self):
        self.check(True, "<s>ab", [0, 2, 3])

    def test_not_added(self):
        self.check(False, "ab", [2, 3])
        self.check(None, "ab", [2, 3])


if __name__ == "__main__":
    unittest.main()
