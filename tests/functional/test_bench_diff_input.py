"""
bench_diff.py exits 2, without a traceback, for input it cannot read.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest

from tests.functional.engine_harness import ROOT


SCRIPT = os.path.join(ROOT, "tools", "bench_diff.py")
RECORD = {"backend": "scalar", "op": "matmul_f32", "m": 1, "n": 1, "k": 256,
          "giga_ops_per_s": 1.0}


class BenchDiffInput(unittest.TestCase):
    def diff(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            good, other = os.path.join(tmp, "good"), os.path.join(tmp, "other")
            with open(good, "w") as f:
                json.dump({"records": [RECORD]}, f)
            if text is not None:
                with open(other, "w") as f:
                    f.write(text)
            return subprocess.run([sys.executable, SCRIPT, good, other],
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE)

    def test_bad_input(self):
        for text in (None, "", "{", "[]", '{"records": [{"op": "x"}]}'):
            with self.subTest(text=text):
                r = self.diff(text)
                self.assertEqual(r.returncode, 2)
                self.assertNotIn(b"Traceback", r.stderr)
                self.assertIn(b"other", r.stderr)

    def test_regression_is_still_1(self):
        slow = dict(RECORD, giga_ops_per_s=0.5)
        self.assertEqual(self.diff(json.dumps({"records": [slow]})).returncode, 1)


if __name__ == "__main__":
    unittest.main()
