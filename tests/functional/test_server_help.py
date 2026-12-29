"""
Requested help goes to stdout; usage after an error goes to stderr.
"""
import unittest

from tests.functional.engine_harness import run


class ServerHelp(unittest.TestCase):
    def test_help(self):
        for flag in ("--help", "-h"):
            r = run("eosllm-server", flag)
            self.assertEqual((r.returncode, r.stderr), (0, b""))
            self.assertIn(b"Usage: eosllm-server", r.stdout)

    def test_bad_option(self):
        r = run("eosllm-server", "--bogus")
        self.assertEqual((r.returncode, r.stdout), (2, b""))
        self.assertIn(b"Usage: eosllm-server", r.stderr)


if __name__ == "__main__":
    unittest.main()
