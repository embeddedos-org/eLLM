"""
eosllm-convert names the argument it does not understand.
"""
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class ConvertBadOption(unittest.TestCase):
    def check(self, args, message):
        r = run("eosllm-convert", "from-gguf", *args)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn(message, r.stderr.decode())
        self.assertIn("Usage: eosllm-convert", r.stderr.decode())

    def test_unknown_option(self):
        self.check(["--bogus", "-o", "x.eosm"], "unknown option: --bogus")
        self.check(["--quant", "q4_k", "m.gguf", "-o", "x"],
                   "unknown option: --quant")

    def test_missing_arguments(self):
        self.check(["m.gguf", "-o"], "-o needs a value")
        self.check(["m.gguf"], "missing -o <output.eosm>")
        self.check(["-o", "x.eosm"], "missing <input.gguf>")

    def test_file_name_with_a_dash(self):
        with tempfile.TemporaryDirectory() as tmp:
            write_model(os.path.join(tmp, "-m.gguf"))
            r = run("eosllm-convert", "from-gguf", "-o", "m.eosm", "--",
                    "-m.gguf", cwd=tmp)
            self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == "__main__":
    unittest.main()
