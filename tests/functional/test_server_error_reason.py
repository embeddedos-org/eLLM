"""
A generation that fails part-way ends with reason "error" and a detail.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerErrorReason(unittest.TestCase):
    def test_context_full(self):
        with tempfile.TemporaryDirectory() as tmp, Server() as srv:
            path = write_model(os.path.join(tmp, "m.gguf"), n_ctx=4, eos=None)
            _, events = srv.generate(
                {"model": path, "prompt": "a", "max_tokens": 10})
        event, data = events[-1]
        self.assertEqual(event, "done")
        self.assertEqual(json.loads(data), {
            "reason": "error", "n_tokens": 4, "detail": "step: out of memory"})
        self.assertEqual(len(events), 5)


if __name__ == "__main__":
    unittest.main()
