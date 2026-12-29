"""
--port must be a whole number from 1 to 65535.
"""
import subprocess
import unittest

from tests.functional.engine_harness import Server, tool


class ServerPortArg(unittest.TestCase):
    def test_bad_values(self):
        for value in ("7777x", "80 80", "", "abc", "0", "-1", "65536",
                      "99999999999999999999"):
            with self.subTest(value=value):
                proc = subprocess.Popen(
                    [tool("eosllm-server"), "--port", value],
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                try:
                    _, err = proc.communicate(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.communicate()
                    self.fail("the server started with --port %r" % value)
                self.assertEqual(proc.returncode, 2)
                self.assertIn("'%s'" % value, err.decode())

    def test_good_value(self):
        with Server() as srv:
            self.assertEqual(srv.request("GET", "/healthz")[0], 200)


if __name__ == "__main__":
    unittest.main()
