"""Register the unpacked extension for the current macOS user."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import sys

BROWSERS = {
    "chrome": "Google/Chrome",
    "brave": "BraveSoftware/Brave-Browser",
    "edge": "Microsoft Edge",
    "arc": "Arc/User Data",
}

parser = argparse.ArgumentParser()
parser.add_argument("extension_id")
parser.add_argument("app", type=Path)
parser.add_argument("--browser", choices=list(BROWSERS), default="chrome")
args = parser.parse_args()
if not re.fullmatch("[a-p]{32}", args.extension_id):
    parser.error("Copy the extension ID from the browser's Extensions page.")
binary = args.app.resolve() / "Contents/MacOS/Rowseed"
if not binary.is_file() or not os.access(binary, os.X_OK):
    parser.error("Specify the path to Rowseed.app.")
root = Path.home() / "Library/Application Support"
hosts = root / BROWSERS[args.browser] / "NativeMessagingHosts"
hosts.mkdir(parents=True, exist_ok=True)
launcher = root / "Rowseed" / ("capture-" + args.browser)
launcher.parent.mkdir(parents=True, exist_ok=True)
command = [sys.executable, "-I", str(Path(__file__).resolve().with_name("host.py")), str(binary)]
launcher.write_text("#!/bin/sh\nexec " + shlex.join(command) + "\n")
launcher.chmod(0o700)
manifest = hosts / "app.rowseed.capture.json"
manifest.write_text(json.dumps({
    "name": "app.rowseed.capture", "description": "Save web links, screenshots, and images to Rowseed",
    "path": str(launcher), "type": "stdio",
    "allowed_origins": ["chrome-extension://" + args.extension_id + "/"]
}, indent=2))
print("Registered", manifest)
