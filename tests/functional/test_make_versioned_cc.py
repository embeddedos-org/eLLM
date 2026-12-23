"""A versioned host compiler gets the same kernels as an unversioned one."""
import os
import shutil
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


@unittest.skipIf(os.name == "nt" or shutil.which("make") is None, "needs make")
class VersionedCompiler(unittest.TestCase):
    def is_cross(self, cc):
        r = subprocess.run(["make", "-pn", "CC=" + cc, "config"], cwd=ROOT,
                           stdout=subprocess.PIPE, check=True)
        values = [line.split(" := ")[1] for line in r.stdout.decode().split("\n")
                  if line.startswith("IS_CROSS := ")]
        self.assertEqual(len(values), 1)
        return values[0] == "1"

    def test_host_compilers(self):
        for cc in ("cc", "gcc", "clang", "gcc-13", "clang-17",
                   "/usr/local/bin/gcc-13"):
            self.assertFalse(self.is_cross(cc), cc)

    def test_cross_compilers(self):
        for cc in ("aarch64-linux-gnu-gcc", "x86_64-w64-mingw32-gcc",
                   "aarch64-linux-gnu-gcc-13"):
            self.assertTrue(self.is_cross(cc), cc)


if __name__ == "__main__":
    unittest.main()
