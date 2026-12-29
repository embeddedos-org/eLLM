"""
bench_diff.py fails when it compared nothing.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest

from tests.functional.engine_harness import ROOT


SCRIPT = os.path.join(ROOT, "tools", "bench_diff.py")


def record(backend):
    return {"backend": backend, "op": "matmul_f32", "m": 1, "n": 1, "k": 256,
            "giga_ops_per_s": 1.0}


class BenchDiffEmpty(unittest.TestCase):
    def diff(self, base, cand):
        with tempfile.TemporaryDirectory() as tmp:
            paths = []
            for name, backends in (("base", base), ("cand", cand)):
                paths.append(os.path.join(tmp, name))
                with open(paths[-1], "w") as f:
                    json.dump({"records": [record(b) for b in backends]}, f)
            return subprocess.run([sys.executable, SCRIPT] + paths,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE).returncode

    def test_nothing_in_common(self):
        self.assertEqual(self.diff(["scalar"], []), 1)
        self.assertEqual(self.diff(["scalar"], ["other"]), 1)
        self.assertEqual(self.diff([], []), 1)

    def test_new_and_removed_records_are_allowed(self):
        self.assertEqual(self.diff(["scalar", "old"], ["scalar", "new"]), 0)


if __name__ == "__main__":
    unittest.main()
