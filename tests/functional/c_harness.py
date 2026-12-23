"""
tests/functional/c_harness.py - compile and run a C program against the engine.

For behaviour that is only visible through the C API. Skips the test when
there is no C compiler or libeosllm.a has not been built (`make`).
"""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def run_c(source, *args):
    """Returns the CompletedProcess of the compiled program."""
    cc = os.environ.get("CC") or shutil.which("cc")
    lib = os.path.join(ROOT, "libeosllm.a")
    if not cc or os.name == "nt" or not os.path.exists(lib):
        raise unittest.SkipTest("needs a C compiler and libeosllm.a")
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = os.path.join(tmp, "t.c"), os.path.join(tmp, "t")
        with open(src, "w") as f:
            f.write(source)
        subprocess.run([cc, "-std=c99", "-Wall", "-Werror",
                        "-I" + os.path.join(ROOT, "include"), src, lib, "-lm",
                        "-o", exe], check=True)
        return subprocess.run([exe] + list(args), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, timeout=60)
