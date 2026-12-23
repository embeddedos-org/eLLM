"""
A body whose length is not given gets a 411 or 501, not "empty body".
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server


BODY = b'{"prompt":"a"}'


class ServerLengthRequired(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.srv = Server()
        cls.addClassCleanup(cls.srv.close)

    def status(self, headers, body=b""):
        head = b"POST /generate HTTP/1.1\r\nHost: x\r\n" + headers + b"\r\n"
        return self.srv.raw(head + body).split(b" ", 2)[1]

    def test_no_length(self):
        self.assertEqual(self.status(b""), b"411")

    def test_chunked(self):
        for name in (b"Transfer-Encoding", b"transfer-encoding"):
            self.assertEqual(self.status(name + b": chunked\r\n"), b"501")

    def test_zero_length_is_an_empty_body(self):
        self.assertEqual(self.status(b"Content-Length: 0\r\n"), b"400")

    def test_header_name_inside_the_body(self):
        body = b'{"prompt":"\nTransfer-Encoding: chunked"}'
        self.assertEqual(self.status(
            b"Content-Length: %d\r\n" % len(body), body), b"200")


if __name__ == "__main__":
    unittest.main()
