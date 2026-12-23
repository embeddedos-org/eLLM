"""The macOS signing script picks a certificate codesign can find."""
import os
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HASH = "0123456789ABCDEF0123456789ABCDEF01234567"
NAME = "Developer ID Application: Example Inc (ABCDE12345)"

TOOLS = {
    # Only find-identity prints something the script uses.
    "security": """[ "$1" = find-identity ] || exit 0
echo '  1) FFFF456789ABCDEF0123456789ABCDEF01234567 "Apple Development: A (ABCDE12345)"'
echo '  2) %s "%s"'
echo '     2 valid identities found'
""" % (HASH, NAME),
    # man codesign: a hash, or a substring of the certificate's name.
    "codesign": """while [ $# -gt 0 ]; do
  [ "$1" = --sign ] && {
    [ "$2" = %s ] && exit 0
    case "%s" in *"$2"*) exit 0;; esac
    echo "$2: no identity found" >&2; exit 1; }
  shift
done
""" % (HASH, NAME),
    "xcrun": "",
    "uuidgen": "echo password",
}


@unittest.skipIf(os.name == "nt", "shell script")
class SignIdentity(unittest.TestCase):
    def sign(self, team):
        with tempfile.TemporaryDirectory() as tmp:
            tools, binaries = os.path.join(tmp, "tools"), os.path.join(tmp, "bin")
            os.mkdir(tools)
            os.mkdir(binaries)
            for name, body in TOOLS.items():
                path = os.path.join(tools, name)
                with open(path, "w") as f:
                    f.write("#!/bin/sh\n" + body)
                os.chmod(path, 0o755)
            with open(os.path.join(binaries, "eosllm-cli"), "w") as f:
                f.write("binary")
            env = dict(os.environ, APPLE_TEAM_ID=team,
                       PATH=tools + os.pathsep + os.environ["PATH"])
            for name in ("DEVELOPER_ID_CERT_P12_B64", "DEVELOPER_ID_PASSWORD",
                         "NOTARY_KEY_ID", "NOTARY_ISSUER_ID",
                         "NOTARY_KEY_P8_B64"):
                env["APPLE_" + name] = "eA=="
            return subprocess.run(
                ["bash", os.path.join(ROOT, "tools", "release",
                                      "sign_and_notarize_macos.sh"), binaries],
                env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

    def test_certificate_of_the_team(self):
        r = self.sign("ABCDE12345")
        self.assertEqual(r.returncode, 0, r.stdout)

    def test_no_certificate(self):
        r = self.sign("ZZZZZ99999")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn(b"no Developer ID Application certificate", r.stdout)


if __name__ == "__main__":
    unittest.main()
