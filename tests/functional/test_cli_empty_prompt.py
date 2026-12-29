"""
An empty prompt is an error, not a continuation of token 0.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class CliEmptyPrompt(unittest.TestCase):
    def generate(self, prompt):
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            return run("eosllm-cli", "--model", path, "--prompt", prompt,
                       "--n", "3", "--stream-jsonl")

    def test_empty(self):
        r = self.generate("")
        self.assertEqual(r.returncode, 1)
        lines = r.stdout.decode().splitlines()
        self.assertEqual(len(lines), 1)
        self.assertEqual(json.loads(lines[0])["reason"], "error")
        self.assertIn(b"no input", r.stderr)

    def test_not_empty(self):
        r = self.generate("a")
        self.assertEqual(r.returncode, 0)
        self.assertEqual(json.loads(r.stdout.splitlines()[0]),
                         {"t": "b", "i": 3})


if __name__ == "__main__":
    unittest.main()
