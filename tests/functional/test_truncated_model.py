"""
Opening a truncated model file always leaves an error message.
"""
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class TruncatedModel(unittest.TestCase):
    def test_every_length(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            with open(path, "rb") as f:
                data = f.read()
            for size in list(range(4, 400, 23)) + [len(data) // 2, len(data) - 1]:
                with self.subTest(size=size):
                    with open(path, "wb") as f:
                        f.write(data[:size])
                    r = run("eosllm-cli", "--metadata", path)
                    self.assertEqual(r.returncode, 1)
                    self.assertIn(b"[error] ", r.stderr)


if __name__ == "__main__":
    unittest.main()
