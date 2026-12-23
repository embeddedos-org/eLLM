"""
--metadata prints the hyperparameters under the model's architecture.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import F32, run, write_model


class CliMetadataArch(unittest.TestCase):
    def test_hyperparameters(self):
        for arch in ("llama", "qwen2"):
            with self.subTest(arch=arch), tempfile.TemporaryDirectory() as tmp:
                path = write_model(
                    os.path.join(tmp, "m.gguf"), arch=arch, n_ctx=48,
                    extra=[(arch + ".rope.freq_base", F32, 500000.0)])
                r = run("eosllm-cli", "--metadata", path)
                self.assertEqual(r.returncode, 0)
                meta = json.loads(r.stdout)["metadata"]
                self.assertEqual(meta[arch + ".context_length"], 48)
                self.assertEqual(meta[arch + ".embedding_length"], 4)
                self.assertEqual(meta[arch + ".block_count"], 1)
                self.assertEqual(meta[arch + ".rope.freq_base"], 500000)
                self.assertNotIn(arch + ".attention.head_count_kv", meta)


if __name__ == "__main__":
    unittest.main()
