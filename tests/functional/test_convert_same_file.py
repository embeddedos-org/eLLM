"""
eosllm-convert never overwrites its own input.
"""
import os
import tempfile
import unittest

from tests.functional.engine_harness import run, write_model


class ConvertSameFile(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = write_model(self.p("m.gguf"))
        with open(self.path, "rb") as f:
            self.original = f.read()

    def p(self, name):
        return os.path.join(self.tmp.name, name)

    def assert_refused(self, out):
        r = run("eosllm-convert", "from-gguf", self.path, "-o", out)
        with open(self.path, "rb") as f:
            self.assertEqual(f.read(), self.original, "the input was changed")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn(b"same file", r.stderr)

    def test_same_path(self):
        self.assert_refused(self.path)

    def test_other_spelling(self):
        self.assert_refused(self.p("./m.gguf"))

    def test_links(self):
        os.symlink(self.path, self.p("sym.eosm"))
        os.link(self.path, self.p("hard.eosm"))
        self.assert_refused(self.p("sym.eosm"))
        self.assert_refused(self.p("hard.eosm"))

    def test_existing_other_file_is_replaced(self):
        out = self.p("out.eosm")
        with open(out, "wb") as f:
            f.write(b"old")
        r = run("eosllm-convert", "from-gguf", self.path, "-o", out)
        self.assertEqual(r.returncode, 0)
        with open(out, "rb") as f:
            self.assertEqual(f.read(4), b"EOSM")


if __name__ == "__main__":
    unittest.main()
