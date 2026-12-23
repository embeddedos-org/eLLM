"""
Every command-line tool with a --version reports the same engine and ABI.
"""
import re
import unittest

from tests.functional.engine_harness import run


class ToolVersions(unittest.TestCase):
    def test_same_version_and_abi(self):
        found = set()
        for name in ("eosllm-cli", "eosllm-convert"):
            for flag in ("--version", "-V"):
                r = run(name, flag)
                self.assertEqual((r.returncode, r.stderr), (0, b""), name)
                m = re.match(r"\S+ (\d+\.\d+\.\d+) abi=(\d+)", r.stdout.decode())
                self.assertIsNotNone(m, r.stdout)
                found.add(m.groups())
        self.assertEqual(len(found), 1, found)


if __name__ == "__main__":
    unittest.main()
