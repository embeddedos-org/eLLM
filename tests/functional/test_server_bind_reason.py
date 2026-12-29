"""
A failed bind reports the system's reason.
"""
import errno
import os
import unittest

from tests.functional.engine_harness import Server, run


class ServerBindReason(unittest.TestCase):
    def test_port_in_use(self):
        with Server() as srv:
            r = run("eosllm-server", "--port", str(srv.port))
        self.assertEqual(r.returncode, 1)
        self.assertIn(os.strerror(errno.EADDRINUSE), r.stderr.decode())


if __name__ == "__main__":
    unittest.main()
