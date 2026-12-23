"""
HEAD returns the headers of the GET response without the body.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


class ServerHead(unittest.TestCase):
    def test_head_matches_get(self):
        with Server() as srv:
            for path in ("/healthz", "/caps"):
                with self.subTest(path=path):
                    get = srv.request("GET", path)
                    head = srv.request("HEAD", path)
                    self.assertEqual(get[0], 200)
                    self.assertEqual(head[:2], get[:2])
                    self.assertEqual(head[2], b"")
                    self.assertGreater(len(get[2]), 0)


if __name__ == "__main__":
    unittest.main()
