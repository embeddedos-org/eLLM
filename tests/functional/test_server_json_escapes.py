"""
eosllm-server decodes every JSON string escape in a request.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerJsonEscapes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        # One token for each byte of the characters below. The model
        # continues the last byte of each with "a".
        text = "\u00e9\u20ac\U0001f600\b\f"
        tokens = ["<s>", "</s>", "a"] + ["<0x%02X>" % b for b in text.encode()]
        last = ["<0x%02X>" % c.encode()[-1] for c in text]
        cls.path = write_model(os.path.join(cls.tmp.name, "m.gguf"), tokens,
                               {tokens.index(t): 2 for t in last}, eos=None)
        cls.srv = Server()
        cls.addClassCleanup(cls.srv.close)

    def post(self, prompt):
        body = '{"model":"%s","prompt":"%s","max_tokens":1}' % (self.path, prompt)
        return self.srv.generate(body.encode())

    def test_escapes_are_decoded(self):
        for prompt in (r"\u00e9", r"\u20AC", r"\ud83d\ude00", r"\b", r"\f"):
            with self.subTest(prompt=prompt):
                status, events = self.post(prompt)
                self.assertEqual(status, 200)
                self.assertEqual(events[0], ("token", b'{"t":"a","i":2}'))

    def test_malformed_escapes_are_rejected(self):
        for prompt in (r"\u12", r"\uzzzz", r"\ud83d", r"\ud83dx", r"\ude00",
                       r"\q", r"a\u0000b"):
            with self.subTest(prompt=prompt):
                self.assertEqual(self.post(prompt)[0], 400)


if __name__ == "__main__":
    unittest.main()
