"""
A converted model generates what the original does, whatever its architecture.
"""
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class ConvertArchitecture(unittest.TestCase):
    def test_same_output(self):
        for arch in ("llama", "qwen2"):
            with self.subTest(arch=arch), tempfile.TemporaryDirectory() as tmp:
                gguf = write_model(os.path.join(tmp, "m.gguf"), arch=arch)
                eosm = os.path.join(tmp, "m.eosm")
                r = run("eosllm-convert", "from-gguf", gguf, "-o", eosm)
                self.assertEqual(r.returncode, 0, r.stderr)
                out = [run("eosllm-cli", "--model", path, "--prompt", "a",
                           "--n", "5") for path in (gguf, eosm)]
                self.assertEqual(out[0].stdout, b"ab\n")
                self.assertEqual(out[1].stdout, b"ab\n", out[1].stderr)


if __name__ == "__main__":
    unittest.main()
