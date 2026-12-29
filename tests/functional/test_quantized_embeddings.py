"""
A model with a q8_0 token embedding decodes like the reference.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import Model, engine_records


class QuantizedEmbeddings(unittest.TestCase):
    def test_matches_reference(self):
        for seed in range(3):
            with self.subTest(seed=seed), tempfile.TemporaryDirectory() as tmp:
                m = Model(seed=seed, n_embd=32)
                m.quantize("token_embd.weight")
                path = m.write(os.path.join(tmp, "m.gguf"))
                r, records = engine_records(path, "hello", 20)
                self.assertEqual(r.returncode, 0, r.stderr)
                prompt = [m.tokens.index(c) for c in "hello"]
                self.assertEqual([x["i"] for x in records[:-1]],
                                 m.generate(prompt, 20))


if __name__ == "__main__":
    unittest.main()
