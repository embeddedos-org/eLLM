"""
A string over its limit is a 413 that names it, not a malformed one.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


class ServerLongPrompt(unittest.TestCase):
    def post(self, body):
        with Server() as srv:
            status, _, payload = srv.request(
                "POST", "/generate", json.dumps(body).encode())
            return status, payload.decode()

    def test_prompt_at_the_limit(self):
        self.assertEqual(self.post({"prompt": "a" * 8191})[0], 200)

    def test_prompt_over_the_limit(self):
        status, text = self.post({"prompt": "a" * 8192})
        self.assertEqual(status, 413)
        self.assertIn("prompt", text)
        self.assertIn("8191", text)

    def test_model_over_the_limit(self):
        status, text = self.post({"prompt": "a", "model": "m" * 2048})
        self.assertEqual(status, 413)
        self.assertIn("model", text)

    def test_unterminated_prompt_is_malformed(self):
        with Server() as srv:
            status, _, _ = srv.request("POST", "/generate", b'{"prompt":"a')
        self.assertEqual(status, 400)


if __name__ == "__main__":
    unittest.main()
