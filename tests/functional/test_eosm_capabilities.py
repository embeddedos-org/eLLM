"""
An .eosm file that needs a missing capability is refused.
"""
import hashlib
import os
import struct
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class EosmCapabilities(unittest.TestCase):
    def open_with(self, bit=None):
        with tempfile.TemporaryDirectory() as tmp:
            gguf = write_model(os.path.join(tmp, "m.gguf"))
            path = os.path.join(tmp, "m.eosm")
            r = run("eosllm-convert", "from-gguf", gguf, "-o", path)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(path, "rb") as f:
                data = bytearray(f.read()[:-32])
            # The capability bits follow the 64-byte header.
            bits, = struct.unpack_from("<Q", data, 64)
            if bit is not None:
                struct.pack_into("<Q", data, 64, bits | 1 << bit)
            with open(path, "wb") as f:
                f.write(data + hashlib.sha256(data).digest())
            return run("eosllm-cli", "--metadata", path)

    def test_supported(self):
        for bit in (None, 0, 1, 8):
            with self.subTest(bit=bit):
                self.assertEqual(self.open_with(bit).returncode, 0)

    def test_missing(self):
        # Vision, audio, fusion adapters, reserved, experimental.
        for bit in (9, 10, 16, 40, 63):
            with self.subTest(bit=bit):
                r = self.open_with(bit)
                self.assertEqual(r.returncode, 1)
                self.assertIn(b"capability", r.stderr)


if __name__ == "__main__":
    unittest.main()
