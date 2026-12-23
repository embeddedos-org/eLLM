"""
A UTF-8 character built from several tokens is written whole.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class CliUtf8(unittest.TestCase):
    def output(self, pieces, *flags):
        tokens = ["<s>", "</s>", "a"] + list(pieces)
        last = len(tokens) - 1
        chain = {i: i + 1 for i in range(2, last)}
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"), tokens, chain)
            return run("eosllm-cli", "--model", path, "--prompt", "a",
                       "--n", str(len(pieces)), *flags).stdout

    def texts(self, *pieces):
        lines = self.output(pieces, "--stream-jsonl").decode("utf-8")
        records = [json.loads(line) for line in lines.splitlines()]
        self.assertEqual(records[-1]["n_tokens"], len(pieces))
        return [r["t"] for r in records[:-1]]

    def test_split_character(self):
        self.assertEqual(self.texts("<0xE2>", "<0x82>", "<0xAC>", "b"),
                         ["", "", "\u20ac", "b"])

    def test_four_byte_character(self):
        self.assertEqual(self.texts("<0xF0>", "<0x9F>", "<0x98>", "<0x80>"),
                         ["", "", "", "\U0001f600"])

    def test_whole_characters_pass_through(self):
        self.assertEqual(self.texts("\u00e9t\u00e9", "\U0001f600"),
                         ["\u00e9t\u00e9", "\U0001f600"])

    def test_invalid_bytes_are_replaced(self):
        self.assertEqual("".join(self.texts("<0xE2>", "b", "<0xFF>")),
                         "\ufffdb\ufffd")

    def test_plain_text_is_not_changed(self):
        self.assertEqual(self.output(["<0xE2>", "<0x82>", "<0xAC>"]),
                         "a\u20ac\n".encode())


if __name__ == "__main__":
    unittest.main()
