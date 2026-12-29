"""
A model that lacks a key or tensor gets an error that names it.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import Model, engine_records


class MissingModelParts(unittest.TestCase):
    def error(self, tensor=None, key=None):
        m = Model()
        if tensor:
            del m.dims[tensor]
        with tempfile.TemporaryDirectory() as tmp:
            path = m.write(os.path.join(tmp, "m.gguf"))
            if key:
                with open(path, "rb") as f:
                    data = f.read()
                other = key[:-1] + "X"
                self.assertEqual(data.count(key.encode()), 1)
                with open(path, "wb") as f:
                    f.write(data.replace(key.encode(), other.encode()))
            r, _ = engine_records(path, "a", 1)
        self.assertEqual(r.returncode, 1)
        return r.stderr.decode()

    def test_tensor(self):
        for name in ("token_embd.weight", "output_norm.weight",
                     "blk.1.ffn_up.weight"):
            self.assertIn("missing tensor " + name, self.error(tensor=name))

    def test_key(self):
        for name in ("block_count", "context_length", "embedding_length"):
            self.assertIn("missing metadata llama." + name,
                          self.error(key="llama." + name))


if __name__ == "__main__":
    unittest.main()
