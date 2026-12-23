"""
A usage error names the option that caused it.
"""
import unittest

from tests.functional.engine_harness import run


class ServerBadOption(unittest.TestCase):
    def check(self, args, message):
        r = run("eosllm-server", *args)
        self.assertEqual(r.returncode, 2)
        self.assertIn(message, r.stderr.decode())
        self.assertIn("Usage: eosllm-server", r.stderr.decode())

    def test_unknown_option(self):
        self.check(["--prot", "8080"], "unknown option '--prot'")

    def test_missing_value(self):
        for opt in ("--port", "--bind", "--allow-origin"):
            self.check([opt], "option '%s' needs a value" % opt)


if __name__ == "__main__":
    unittest.main()
