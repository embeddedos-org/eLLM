"""
A query string does not change which route a request reaches.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


class ServerQueryString(unittest.TestCase):
    def test_query_is_ignored(self):
        with Server() as srv:
            self.assertEqual(srv.request("GET", "/healthz?t=1")[0], 200)
            self.assertEqual(srv.request("GET", "/caps?")[0], 200)
            self.assertEqual(srv.request(
                "POST", "/generate?x=/y", b'{"prompt":"a"}')[0], 200)
            self.assertEqual(srv.request("GET", "/nope?/healthz")[0], 404)


if __name__ == "__main__":
    unittest.main()
