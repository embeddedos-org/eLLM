"""The pip-installed eosllm-convert must not take itself for the C binary."""
import os
import shutil
import sys
import tempfile
import unittest
from unittest import mock

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "eosllm-convert"))
from eosllm_convert import cli  # noqa: E402


@unittest.skipIf(os.name == "nt", "uses executable scripts")
class ConvertLookup(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp)

    def program(self, folder, content):
        path = os.path.join(self.tmp, folder, "eosllm-convert")
        os.makedirs(os.path.dirname(path))
        with open(path, "wb") as f:
            f.write(content)
        os.chmod(path, 0o755)
        return path

    def find(self, *folders):
        path = os.pathsep.join(os.path.join(self.tmp, f) for f in folders)
        # __file__ outside a checkout, as in site-packages.
        with mock.patch.dict(os.environ, {"PATH": path}), \
                mock.patch.object(cli, "__file__", self.tmp + "/a/b/c/cli.py"):
            os.environ.pop("EOSLLM_CONVERT_BIN", None)
            return cli._find_convert_binary()

    def test_wrapper_is_skipped(self):
        self.program("venv", b"#!/usr/bin/env python3\n")
        self.assertIsNone(self.find("venv"))
        binary = self.program("bin", b"\x7fELF")
        self.assertEqual(self.find("venv", "bin"), binary)


if __name__ == "__main__":
    unittest.main()
