"""
A prompt longer than 256 tokens fits when the model's context allows it.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerContextSize(unittest.TestCase):
    def done(self, n_ctx, prompt):
        with tempfile.TemporaryDirectory() as tmp, Server() as srv:
            path = write_model(os.path.join(tmp, "m.gguf"), n_ctx=n_ctx,
                               eos=None)
            _, events = srv.generate(
                {"model": path, "prompt": prompt, "max_tokens": 4})
            return json.loads(events[-1][1])

    def test_long_prompt(self):
        self.assertEqual(self.done(2048, "a" * 300),
                         {"reason": "max", "n_tokens": 4})

    def test_model_context_is_still_the_limit(self):
        self.assertEqual(self.done(100, "a" * 300)["reason"], "error")


if __name__ == "__main__":
    unittest.main()
