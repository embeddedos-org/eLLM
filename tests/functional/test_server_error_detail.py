"""
A failed engine call reports eos_last_error() in the done event's detail.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


class ServerErrorDetail(unittest.TestCase):
    def detail(self, body):
        with Server() as srv:
            _, events = srv.generate(body)
        self.assertEqual(len(events), 1)
        done = json.loads(events[0][1])
        self.assertEqual(done["reason"], "error")
        return done["detail"]

    def test_missing_model(self):
        detail = self.detail({"prompt": "a", "model": "/no/such/file.gguf"})
        self.assertTrue(detail.startswith("model_open: I/O error"), detail)
        self.assertIn("os.file_open failed", detail)

    def test_message_with_quotes_stays_valid_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "bad.gguf")
            with open(path, "wb") as f:
                f.write(b"XXXX")
            detail = self.detail({"prompt": "a", "model": path})
        self.assertIn("(", detail)


if __name__ == "__main__":
    unittest.main()
