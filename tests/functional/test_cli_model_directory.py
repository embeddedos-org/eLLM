"""
A directory given as the model is an I/O error, not a malformed file.
"""
import tempfile
import unittest

from tests.functional.engine_harness import run


class CliModelDirectory(unittest.TestCase):
    def test_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = run("eosllm-cli", "--metadata", tmp)
        self.assertEqual(r.returncode, 1)
        self.assertIn(b"I/O error", r.stderr)
        self.assertNotIn(b"malformed", r.stderr)


if __name__ == "__main__":
    unittest.main()
