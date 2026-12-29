"""
Requested help goes to stdout; usage after an error goes to stderr.
"""
import unittest

from tests.functional.engine_harness import run


class CliHelp(unittest.TestCase):
    def test_help(self):
        for flag in ("--help", "-h"):
            r = run("eosllm-cli", flag)
            self.assertEqual((r.returncode, r.stderr), (0, b""))
            self.assertIn(b"Usage: eosllm-cli", r.stdout)

    def test_bad_argument(self):
        r = run("eosllm-cli", "--bogus")
        self.assertEqual((r.returncode, r.stdout), (2, b""))
        self.assertIn(b"Usage: eosllm-cli", r.stderr)


if __name__ == "__main__":
    unittest.main()
