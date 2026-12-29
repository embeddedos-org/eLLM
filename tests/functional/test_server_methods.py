"""
A known route with the wrong method is a 405 with Allow; an unknown path a 404.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


class ServerMethods(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.srv = Server()
        cls.addClassCleanup(cls.srv.close)

    def test_wrong_method(self):
        for method, path, allow in (("GET", "/generate", "POST, OPTIONS"),
                                    ("DELETE", "/generate", "POST, OPTIONS"),
                                    ("POST", "/healthz", "GET, OPTIONS"),
                                    ("PUT", "/caps", "GET, OPTIONS")):
            with self.subTest(method=method, path=path):
                status, headers, _ = self.srv.request(method, path)
                self.assertEqual(status, 405)
                self.assertEqual(headers.get("allow"), allow)

    def test_unknown_path(self):
        for method in ("GET", "POST", "DELETE"):
            with self.subTest(method=method):
                self.assertEqual(self.srv.request(method, "/nope")[0], 404)

    def test_right_method(self):
        self.assertEqual(self.srv.request("GET", "/healthz")[0], 200)


if __name__ == "__main__":
    unittest.main()
