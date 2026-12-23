"""make server-smoke builds every binary it runs."""
import os
import shutil
import subprocess
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


@unittest.skipIf(os.name == "nt" or shutil.which("make") is None, "needs make")
class ServerSmokeDeps(unittest.TestCase):
    def test_builds_what_it_runs(self):
        for tool in ("eosllm-server", "eosllm-cli"):
            source = "tools/%s/main.c" % tool
            # -W: act as if the source had just changed; -n: only print.
            r = subprocess.run(["make", "-n", "-W", source, "server-smoke"],
                               cwd=ROOT, stdout=subprocess.PIPE, check=True)
            self.assertIn("-o tools/%s/%s\n" % (tool, tool), r.stdout.decode())


if __name__ == "__main__":
    unittest.main()
