"""
The --stream-jsonl terminator reports the generation's time and rate.
"""
import json
import os
import tempfile
import time
import unittest

from tests.functional.engine_harness import run, write_model


class CliTiming(unittest.TestCase):
    def test_ms_and_rate(self):
        n = 1500
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"), n_ctx=2000,
                               eos=None)
            start = time.monotonic()
            r = run("eosllm-cli", "--model", path, "--prompt", "a",
                    "--n", str(n), "--stream-jsonl")
            elapsed_ms = (time.monotonic() - start) * 1000
        done = json.loads(r.stdout.splitlines()[-1])
        self.assertEqual(done["n_tokens"], n)
        self.assertIsInstance(done["ms"], int)
        self.assertGreater(done["ms"], 0)
        self.assertLessEqual(done["ms"], elapsed_ms + 1)
        # tok_per_s comes from nanoseconds, ms is rounded down.
        self.assertGreaterEqual(done["tok_per_s"], n * 1000 // (done["ms"] + 1) - 1)
        self.assertLessEqual(done["tok_per_s"], n * 1000 // done["ms"] + 1)


if __name__ == "__main__":
    unittest.main()
