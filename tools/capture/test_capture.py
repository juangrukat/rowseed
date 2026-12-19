"""Test host registration, message framing and permissions without a browser profile."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent


class CaptureTest(unittest.TestCase):
    def test_native_host(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            app = home / "Test Bundle.app"
            binary = app / "Contents/MacOS/Rowseed"
            binary.parent.mkdir(parents=True)
            binary.write_text('#!/bin/sh\ntest "$1" = --workspace-request || exit 1\ncat\n')
            binary.chmod(0o700)
            extension_id = "abcd" * 8
            subprocess.run([sys.executable, ROOT / "install.py", extension_id, app], check=True,
                           env=dict(os.environ, HOME=tmp))
            path = home / "Library/Application Support/Google/Chrome/NativeMessagingHosts/app.rowseed.capture.json"
            manifest = json.loads(path.read_text())
            self.assertEqual(manifest["allowed_origins"], [f"chrome-extension://{extension_id}/"])

            def call(method, **params):
                data = json.dumps({"method": method, "params": params}).encode()
                output = subprocess.check_output([manifest["path"]], input=struct.pack("=I", len(data)) + data)
                self.assertEqual(struct.unpack("=I", output[:4])[0], len(output) - 4)
                return json.loads(output[4:])

            self.assertIn("error", call("query_sql", sql="SELECT 1"))
            self.assertEqual(call("list_libraries", unwanted=True),
                             {"version": 1, "method": "list_libraries", "params": {}})
            forwarded = call("save_link", id=3, url="https://example.org", title="Café", unwanted=True)
            self.assertEqual(forwarded["params"]["title"], "Café")
            self.assertNotIn("unwanted", forwarded["params"])


if __name__ == "__main__":
    unittest.main()
