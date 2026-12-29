"""
Probing for the file format does not log errors.
"""
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class EosmOpenQuiet(unittest.TestCase):
    def test_eosm_opens_without_errors(self):
        with tempfile.TemporaryDirectory() as tmp:
            gguf = write_model(os.path.join(tmp, "m.gguf"))
            eosm = os.path.join(tmp, "m.eosm")
            r = run("eosllm-convert", "from-gguf", gguf, "-o", eosm)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = run("eosllm-cli", "--metadata", eosm)
        self.assertEqual((r.returncode, r.stderr), (0, b""))
        self.assertIn(b"llama", r.stdout)

    def test_unknown_format_names_both(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "x.bin")
            with open(path, "wb") as f:
                f.write(b"XXXXYYYY")
            r = run("eosllm-cli", "--metadata", path)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stderr.count(b"[error]"), 1)
        self.assertIn(b"GGUF", r.stderr)
        self.assertIn(b".eosm", r.stderr)


if __name__ == "__main__":
    unittest.main()
