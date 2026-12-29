"""make server-smoke works while another program uses port 7787."""
import os
import shutil
import socket
import subprocess
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


class Other(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"another program")

    def log_message(self, *args):
        pass


@unittest.skipIf(os.name == "nt" or not (shutil.which("make") and shutil.which("curl")),
                 "needs make and curl")
class ServerSmokePort(unittest.TestCase):
    def test_port_in_use(self):
        try:
            other = HTTPServer(("127.0.0.1", 7787), Other)
        except OSError:
            other = None    # something uses the port already
        if other:
            self.addCleanup(other.server_close)
            self.addCleanup(other.shutdown)
            threading.Thread(target=other.serve_forever, daemon=True).start()
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            free = str(s.getsockname()[1])
        r = subprocess.run(["make", "server-smoke"], cwd=ROOT, timeout=120,
                           env=dict(os.environ, EOSLLM_TEST_PORT=free),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.assertEqual(r.returncode, 0, r.stdout.decode())
        self.assertIn(b"server-smoke: OK", r.stdout)


if __name__ == "__main__":
    unittest.main()
