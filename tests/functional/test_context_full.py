"""
Running out of context says so.
"""
import os
import tempfile
import unittest

from tests.functional.decoder_reference import Model, engine_records


class ContextFull(unittest.TestCase):
    def test_message(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Model(n_ctx=16).write(os.path.join(tmp, "m.gguf"))
            for prompt, emitted in (("hello", 12), ("a" * 20, 0)):
                with self.subTest(prompt=prompt):
                    r, records = engine_records(path, prompt, 20)
                    self.assertEqual(r.returncode, 1)
                    self.assertEqual(records[-1]["n_tokens"], emitted)
                    self.assertIn(b"the context is full (16 tokens)", r.stderr)


if __name__ == "__main__":
    unittest.main()
