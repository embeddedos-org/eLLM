"""
eosllm-server ends a stream at the model's end-of-sequence token.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerEos(unittest.TestCase):
    def generate(self, **model):
        with tempfile.TemporaryDirectory() as tmp, Server() as srv:
            path = write_model(os.path.join(tmp, "m.gguf"), **model)
            status, events = srv.generate(
                {"model": path, "prompt": "a", "max_tokens": 5})
            self.assertEqual(status, 200)
            return [(e, json.loads(d)) for e, d in events]

    def test_stops_at_eos(self):
        self.assertEqual(self.generate(), [
            ("token", {"t": "b", "i": 3}),
            ("done", {"reason": "eos", "n_tokens": 1})])

    def test_model_without_eos_id_runs_to_max_tokens(self):
        events = self.generate(eos=None)
        self.assertEqual(events[-1],
                         ("done", {"reason": "max", "n_tokens": 5}))


if __name__ == "__main__":
    unittest.main()
