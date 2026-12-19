"""One Chrome native message per process. Only the two capture methods are exposed."""
import json
import struct
import subprocess
import sys


def respond(stream, binary):
    length, = struct.unpack("=I", stream.read(4))
    if not 0 < length <= 524288:
        raise ValueError("Invalid message size.")
    message = json.loads(stream.read(length))
    if not isinstance(message, dict):
        raise ValueError("Invalid message.")
    method = message.get("method")
    params = {}
    if method == "save_link":
        data = message.get("params")
        if not isinstance(data, dict):
            raise ValueError("Invalid link.")
        params = {key: data.get(key, "") for key in ("id", "target", "url", "title", "tags", "notes")}
    elif method != "list_libraries":
        raise ValueError("Unsupported action.")
    payload = json.dumps({"version": 1, "method": method, "params": params}, ensure_ascii=False)
    process = subprocess.run([binary, "--workspace-request"], input=payload.encode(),
                             stdout=subprocess.PIPE, timeout=22)
    if not process.stdout:
        raise ValueError("Open the Qt 6 build of Rowseed and try again.")
    return json.loads(process.stdout)


if __name__ == "__main__":
    try:
        reply = respond(sys.stdin.buffer, sys.argv[1])
    except (OSError, ValueError, struct.error, subprocess.TimeoutExpired) as error:
        reply = {"error": {"message": str(error)}}
    body = json.dumps(reply, ensure_ascii=False).encode()
    sys.stdout.buffer.write(struct.pack("=I", len(body)) + body)
