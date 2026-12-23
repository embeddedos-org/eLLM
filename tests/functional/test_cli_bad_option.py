"""
A usage error names the argument that caused it.
"""
import unittest

from tests.functional.engine_harness import run


class CliBadOption(unittest.TestCase):
    def check(self, args, message):
        r = run("eosllm-cli", *args)
        self.assertEqual((r.returncode, r.stdout), (2, b""))
        self.assertIn("eosllm-cli: " + message, r.stderr.decode())
        self.assertIn("Usage: eosllm-cli", r.stderr.decode())

    def test_unknown_option(self):
        self.check(["--model", "m", "--promt", "hi"], "unknown option '--promt'")

    def test_missing_value(self):
        for opt in ("--model", "--prompt", "--n", "--max-tokens", "--ctx",
                    "--scheduler", "--metadata"):
            self.check([opt], "option '%s' needs a value" % opt)

    def test_missing_required(self):
        self.check(["--prompt", "hi"],
                   "--model and --prompt are required (missing --model)")
        self.check(["--model", "m"],
                   "--model and --prompt are required (missing --prompt)")


if __name__ == "__main__":
    unittest.main()
