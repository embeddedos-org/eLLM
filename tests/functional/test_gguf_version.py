"""
An old GGUF version is a version mismatch, not a malformed file.
"""
import os
import struct
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class GgufVersion(unittest.TestCase):
    def open_with_version(self, version):
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            with open(path, "r+b") as f:
                f.seek(4)
                f.write(version)
            return run("eosllm-cli", "--metadata", path)

    def test_old_version(self):
        r = self.open_with_version(struct.pack("<I", 2))
        self.assertEqual(r.returncode, 1)
        self.assertIn(b"version 2 is not supported", r.stderr)
        self.assertNotIn(b"malformed", r.stderr)

    def test_big_endian(self):
        r = self.open_with_version(struct.pack(">I", 3))
        self.assertEqual(r.returncode, 1)
        self.assertIn(b"big-endian", r.stderr)

    def test_supported_version(self):
        self.assertEqual(self.open_with_version(struct.pack("<I", 3)).returncode, 0)


if __name__ == "__main__":
    unittest.main()
