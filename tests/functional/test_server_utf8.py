"""
A UTF-8 character built from several tokens reaches the client whole.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerUtf8(unittest.TestCase):
    def texts(self, *pieces):
        """Token texts when the model generates the given vocabulary pieces."""
        tokens = ["<s>", "</s>", "a"] + list(pieces)
        last = len(tokens) - 1
        chain = {i: i + 1 for i in range(2, last)}
        with tempfile.TemporaryDirectory() as tmp, Server() as srv:
            path = write_model(os.path.join(tmp, "m.gguf"), tokens, chain)
            _, events = srv.generate({"model": path, "prompt": "a",
                                      "max_tokens": len(pieces)})
        data = [json.loads(d.decode("utf-8")) for _, d in events]
        self.assertEqual(data[-1]["n_tokens"], len(pieces))
        return [d["t"] for d in data[:-1]]

    def test_split_character(self):
        self.assertEqual(self.texts("<0xE2>", "<0x82>", "<0xAC>", "b"),
                         ["", "", "\u20ac", "b"])

    def test_four_byte_character(self):
        self.assertEqual(
            self.texts("<0xF0>", "<0x9F>", "<0x98>", "<0x80>"),
            ["", "", "", "\U0001f600"])

    def test_whole_characters_pass_through(self):
        self.assertEqual(self.texts("\u00e9t\u00e9", "\U0001f600"),
                         ["\u00e9t\u00e9", "\U0001f600"])

    def test_invalid_bytes_are_replaced(self):
        self.assertEqual("".join(self.texts("<0xE2>", "b", "<0xFF>")),
                         "\ufffdb\ufffd")


if __name__ == "__main__":
    unittest.main()
