"""
`eosllm-cli --caps` and `GET /caps` report the same keys and values.
"""
import json
import unittest

from tests.functional.engine_harness import Server, run


class CliCaps(unittest.TestCase):
    def test_matches_server(self):
        cli = json.loads(run("eosllm-cli", "--caps").stdout)
        with Server() as srv:
            server = json.loads(srv.request("GET", "/caps")[2])
        server.pop("server_version")
        self.assertEqual(cli, server)


if __name__ == "__main__":
    unittest.main()
