"""
A failed conversion leaves the output path as it was.
"""
import os
import signal
import tempfile
import unittest

try:
    import resource
except ImportError:     # Windows
    resource = None

from tests.functional.engine_harness import run, write_model


@unittest.skipIf(resource is None, "needs POSIX resource limits")
class ConvertPartialOutput(unittest.TestCase):
    def convert(self, tmp, limit=None):
        def set_limit():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))
        path = write_model(os.path.join(tmp, "m.gguf"), n_ctx=2000)
        return run("eosllm-convert", "from-gguf", path, "-o",
                   os.path.join(tmp, "out.eosm"),
                   preexec_fn=set_limit if limit else None)

    def test_failed_write(self):
        for old in (None, b"old contents"):
            with self.subTest(old=old), tempfile.TemporaryDirectory() as tmp:
                out = os.path.join(tmp, "out.eosm")
                if old is not None:
                    with open(out, "wb") as f:
                        f.write(old)
                before = set(os.listdir(tmp)) | {"m.gguf"}
                self.assertEqual(self.convert(tmp, 1024).returncode, 1)
                self.assertEqual(set(os.listdir(tmp)), before)
                if old is not None:
                    with open(out, "rb") as f:
                        self.assertEqual(f.read(), old)

    def test_device_and_link_are_written_in_place(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = write_model(os.path.join(tmp, "m.gguf"))
            r = run("eosllm-convert", "from-gguf", path, "-o", "/dev/null")
            self.assertEqual(r.returncode, 0, r.stderr)
            link, target = os.path.join(tmp, "l"), os.path.join(tmp, "t")
            os.symlink(target, link)
            r = run("eosllm-convert", "from-gguf", path, "-o", link)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue(os.path.islink(link))
            self.assertGreater(os.path.getsize(target), 0)

    def test_success(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(self.convert(tmp).returncode, 0)
            self.assertEqual(sorted(os.listdir(tmp)), ["m.gguf", "out.eosm"])


if __name__ == "__main__":
    unittest.main()
