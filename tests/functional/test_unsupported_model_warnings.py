"""
Models the decoder computes incorrectly are announced.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import STRING, Model, engine_records


class UnsupportedModelWarnings(unittest.TestCase):
    def warnings(self, arch="llama", extra=(), freqs=False):
        m = Model(arch=arch)
        if freqs:
            m.dims["rope_freqs.weight"] = (4,)
            m.w["rope_freqs.weight"] = [1.0] * 4
        with tempfile.TemporaryDirectory() as tmp:
            path = m.write(os.path.join(tmp, "m.gguf"), extra=extra)
            r, _ = engine_records(path, "a", 1)
        self.assertEqual(r.returncode, 0)
        return r.stderr.decode()

    def test_supported(self):
        none = [("llama.rope.scaling.type", STRING, "none")]
        self.assertEqual(self.warnings(), "")
        self.assertEqual(self.warnings("qwen2"), "")
        self.assertEqual(self.warnings(extra=none), "")

    def test_architecture(self):
        self.assertIn("general.architecture", self.warnings("gemma"))

    def test_rope_scaling(self):
        linear = [("llama.rope.scaling.type", STRING, "linear")]
        self.assertIn("RoPE scaling", self.warnings(extra=linear))
        self.assertIn("RoPE scaling", self.warnings(freqs=True))


if __name__ == "__main__":
    unittest.main()
