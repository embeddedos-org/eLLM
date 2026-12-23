"""
A converted file has the metadata that docs/file_format.md requires.
"""
import os
import struct
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class EosmRequiredKeys(unittest.TestCase):
    def test_keys_match_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            gguf = write_model(os.path.join(tmp, "m.gguf"))
            path = os.path.join(tmp, "m.eosm")
            r = run("eosllm-convert", "from-gguf", gguf, "-o", path)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(run("eosllm-cli", "--metadata", path).returncode, 0)
            with open(path, "rb") as f:
                data = f.read()
        version, = struct.unpack_from("<I", data, 4)
        alignment, = struct.unpack_from("<I", data, 48)
        for key, value in ((b"general.eosm.version", version),
                           (b"general.alignment", alignment)):
            # u64 key length, key, u32 type (4 = U32), value
            entry = (struct.pack("<Q", len(key)) + key
                     + struct.pack("<II", 4, value))
            self.assertEqual(data.count(entry), 1, key)


if __name__ == "__main__":
    unittest.main()
