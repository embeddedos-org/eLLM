"""
max_tokens above 8192 is capped there, not replaced by the default.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerMaxTokens(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.path = write_model(os.path.join(cls.tmp.name, "m.gguf"),
                               n_ctx=10000, eos=None)
        cls.srv = Server()
        cls.addClassCleanup(cls.srv.close)

    def n_tokens(self, max_tokens):
        status, events = self.srv.generate(
            {"model": self.path, "prompt": "a", "max_tokens": max_tokens})
        self.assertEqual(status, 200)
        return json.loads(events[-1][1])["n_tokens"]

    def test_valid_value_is_used(self):
        self.assertEqual(self.n_tokens(70), 70)

    def test_large_value_is_capped(self):
        for value in (8193, 10 ** 30):
            with self.subTest(value=value):
                self.assertEqual(self.n_tokens(value), 8192)

    def test_invalid_value_means_the_default(self):
        for value in (0, -1, 1.5, "x"):
            with self.subTest(value=value):
                self.assertEqual(self.n_tokens(value), 64)


if __name__ == "__main__":
    unittest.main()
