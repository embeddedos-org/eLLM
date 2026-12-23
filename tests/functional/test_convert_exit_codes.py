"""
eosllm-convert exits 2 for bad arguments and 1 for a failed conversion.
"""
import unittest

from tests.functional.engine_harness import run


class ConvertExitCodes(unittest.TestCase):
    def code(self, *args):
        return run("eosllm-convert", *args).returncode

    def test_usage_errors(self):
        for args in ([], ["nope"], ["from-gguf"], ["from-gguf", "a"],
                     ["from-gguf", "a", "b", "-o", "c"]):
            with self.subTest(args=args):
                self.assertEqual(self.code(*args), 2)

    def test_failed_conversion(self):
        self.assertEqual(
            self.code("from-gguf", "/no/such.gguf", "-o", "/dev/null"), 1)

    def test_help(self):
        self.assertEqual(self.code("--help"), 0)


if __name__ == "__main__":
    unittest.main()
