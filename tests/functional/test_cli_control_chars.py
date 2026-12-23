"""
--stream-jsonl keeps control characters, as JSON escapes.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class CliControlChars(unittest.TestCase):
    def test_control_characters_are_kept(self):
        text = "x\x01\b\f\x1b\n\r\t\"\\y" + "\x02" * 50
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"),
                               ["<s>", "</s>", "a", text])
            r = run("eosllm-cli", "--model", path, "--prompt", "a",
                    "--n", "1", "--stream-jsonl")
        self.assertEqual(json.loads(r.stdout.splitlines()[0]),
                         {"t": text, "i": 3})


if __name__ == "__main__":
    unittest.main()
