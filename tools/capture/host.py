"""One Chrome native message per process. Only curated capture methods are exposed."""
import base64
import json
import mimetypes
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request

MAX_DOWNLOAD_BYTES = 25 * 1024 * 1024


def _forward(binary, method, params):
    payload = json.dumps({"version": 1, "method": method, "params": params}, ensure_ascii=False)
    process = subprocess.run([binary, "--workspace-request"], input=payload.encode(),
                             stdout=subprocess.PIPE, timeout=22)
    if not process.stdout:
        raise ValueError("Open the Qt 6 build of Rowseed and try again.")
    return json.loads(process.stdout)


def _save_temp_file(binary, lib_id, target, filename, data):
    with tempfile.TemporaryDirectory(prefix="rowseed-capture-") as tmp:
        dest = Path(tmp) / filename
        dest.write_bytes(data)
        return _forward(binary, "import_library_files", {
            "collection_id": lib_id,
            "target": target,
            "paths": [str(dest)],
        })


def respond(stream, binary):
    length, = struct.unpack("=I", stream.read(4))
    if not 0 < length <= 16 * 1024 * 1024:
        raise ValueError("Invalid message size.")
    message = json.loads(stream.read(length))
    if not isinstance(message, dict):
        raise ValueError("Invalid message.")
    method = message.get("method")
    if method == "save_link":
        data = message.get("params")
        if not isinstance(data, dict):
            raise ValueError("Invalid link.")
        params = {key: data.get(key, "") for key in ("id", "target", "url", "title", "tags", "notes")}
        return _forward(binary, "save_link", params)
    if method == "list_libraries":
        return _forward(binary, "list_libraries", {})
    if method == "save_screenshot":
        data = message.get("params")
        if not isinstance(data, dict):
            raise ValueError("Invalid screenshot.")
        data_url = str(data.get("data_url") or "")
        prefix = "data:image/png;base64,"
        if not data_url.startswith(prefix):
            raise ValueError("Expected PNG screenshot data.")
        raw = base64.b64decode(data_url[len(prefix):])
        slug = re.sub(r"[^A-Za-z0-9._-]+", "_", str(data.get("title") or "screenshot")).strip("._")[:60]
        return _save_temp_file(binary, data.get("id"), data.get("target", ""),
                               f"{slug or 'screenshot'}.png", raw)
    if method == "save_asset":
        data = message.get("params")
        if not isinstance(data, dict):
            raise ValueError("Invalid asset.")
        image_url = str(data.get("image_url") or "").strip()
        parsed = urllib.parse.urlparse(image_url)
        if parsed.scheme not in {"http", "https"} or not parsed.netloc:
            raise ValueError("Provide a valid http:// or https:// image URL.")
        req = urllib.request.Request(image_url, headers={"User-Agent": "Rowseed/2.7"})
        with urllib.request.urlopen(req, timeout=20) as resp:
            ctype = (resp.headers.get("Content-Type") or "").split(";")[0].strip().lower()
            raw = resp.read(MAX_DOWNLOAD_BYTES + 1)
            if len(raw) > MAX_DOWNLOAD_BYTES or not raw:
                raise ValueError("Asset size out of range.")
        name = re.sub(r"[^A-Za-z0-9._-]+", "_", Path(urllib.parse.unquote(parsed.path)).name).strip("._")
        ext = Path(name).suffix if name else ""
        if not ext and ctype:
            ext = mimetypes.guess_extension(ctype) or ".png"
            if ext == ".jpe":
                ext = ".jpg"
        filename = name if (name and Path(name).suffix) else f"{name or 'asset'}{ext or '.png'}"
        return _save_temp_file(binary, data.get("id"), data.get("target", ""), filename, raw)
    raise ValueError("Unsupported action.")


if __name__ == "__main__":
    try:
        reply = respond(sys.stdin.buffer, sys.argv[1])
    except (OSError, ValueError, struct.error, subprocess.TimeoutExpired) as error:
        reply = {"error": {"message": str(error)}}
    body = json.dumps(reply, ensure_ascii=False).encode()
    sys.stdout.buffer.write(struct.pack("=I", len(body)) + body)
