"""
NaN logits are never picked; all-NaN logits are an error.
"""
import math
import os
import tempfile
import unittest

from tests.functional.decoder_reference import Model, engine_records


class NanLogits(unittest.TestCase):
    def decode(self, tensor, start, n):
        m = Model(seed=3)
        m.w[tensor][start:start + n] = [math.nan] * n
        with tempfile.TemporaryDirectory() as tmp:
            path = m.write(os.path.join(tmp, "m.gguf"))
            return (m,) + engine_records(path, "hello", 20)

    def test_one_nan_row(self):
        for token in (0, 7):
            with self.subTest(token=token):
                m, r, records = self.decode("output.weight", token * 16, 16)
                self.assertEqual(r.returncode, 0, r.stderr)
                prompt = [m.tokens.index(c) for c in "hello"]
                self.assertEqual([x["i"] for x in records[:-1]],
                                 m.generate(prompt, 20))

    def test_all_nan(self):
        _, r, records = self.decode("output_norm.weight", 0, 16)
        self.assertEqual(r.returncode, 1)
        self.assertEqual([x.get("reason") for x in records], ["error"])
        self.assertIn(b"NaN", r.stderr)


if __name__ == "__main__":
    unittest.main()
