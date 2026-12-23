"""
A failing accept() is reported and does not turn into a busy loop.
"""
import socket
import subprocess
import time
import unittest

try:
    import resource
except ImportError:     # Windows
    resource = None

from tests.functional.engine_harness import free_port, tool


class ServerAcceptFailure(unittest.TestCase):
    @unittest.skipIf(resource is None, "needs POSIX resource limits")
    def test_out_of_descriptors(self):
        port = free_port()
        # stdin, stdout, stderr and the listener use all four descriptors.
        proc = subprocess.Popen(
            [tool("eosllm-server"), "--port", str(port)],
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_NOFILE,
                                                  (4, 4)))
        self.addCleanup(proc.stdout.close)
        self.addCleanup(proc.stderr.close)
        self.assertIn(b"listening", proc.stdout.readline())
        with socket.create_connection(("127.0.0.1", port), 5):
            time.sleep(1.0)
        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        proc.terminate()
        proc.wait()
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        cpu = (after.ru_utime + after.ru_stime
               - before.ru_utime - before.ru_stime)
        self.assertLess(cpu, 0.4)
        self.assertEqual(proc.stderr.read().count(b"accept failed"), 1)


if __name__ == "__main__":
    unittest.main()
