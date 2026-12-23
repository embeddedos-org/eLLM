"""
Control characters in a token reach the client as JSON escapes.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerControlChars(unittest.TestCase):
    def test_control_characters_are_kept(self):
        text = "x\x01\b\f\x1b\n\r\t\"\\y" + "\x02" * 40
        tokens = ["<s>", "</s>", "a", text]
        with tempfile.TemporaryDirectory() as tmp, Server() as srv:
            path = write_model(os.path.join(tmp, "m.gguf"), tokens)
            _, events = srv.generate(
                {"model": path, "prompt": "a", "max_tokens": 1})
        self.assertEqual(json.loads(events[0][1]), {"t": text, "i": 3})


if __name__ == "__main__":
    unittest.main()
