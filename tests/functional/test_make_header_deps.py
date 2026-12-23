"""Changing a header makes the library out of date."""
import os
import shutil
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


@unittest.skipIf(os.name == "nt" or shutil.which("make") is None, "needs make")
class HeaderDeps(unittest.TestCase):
    def out_of_date(self, *args):
        # -q: exit 1 if something would be rebuilt; -W: treat as changed.
        return subprocess.run(["make", "-q", *args, "lib"], cwd=ROOT,
                              stdout=subprocess.DEVNULL).returncode == 1

    def test_header_change(self):
        subprocess.run(["make", "lib"], cwd=ROOT, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.assertFalse(self.out_of_date())
        for header in ("src/core/internal.h", "include/eosllm/eosllm.h",
                       "src/modality/text/text.h"):
            self.assertTrue(self.out_of_date("-W", header), header)


if __name__ == "__main__":
    unittest.main()
