#!/bin/bash
# eosllm-server's `done` event for a failed session open must be valid
# JSON. The detail used to be patched together after snprintf() so the
# event ended in `...(<error>")"}` and the engine error text was not
# escaped; a client's JSON.parse failed and the browser extension
# reported a normal finish instead of the error.
#
# Writes a tiny GGUF with no tokenizer (model_open succeeds, session_open
# fails), POSTs /generate with it, and checks that every SSE data line
# parses as JSON and the done event says reason "error" with a
# session_open detail. Exits non-zero on any mismatch.
# Run in CI (ci.yml) and from `make server-smoke`.
set -uo pipefail
cd "$(dirname "$0")/../.."

SERVER=${EOSLLM_SERVER:-tools/eosllm-server/eosllm-server}
# A port that is free now; the check below makes sure that this server got it.
PORT=${EOSLLM_TEST_PORT:-$(python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')}
TMPDIR_=$(mktemp -d -t eosllm_srv_err.XXXXXX)
LOG="$TMPDIR_/server.log"
MODEL="$TMPDIR_/no-tokenizer.gguf"

python3 - "$MODEL" << 'PY'
import struct, sys

U32, STRING = 4, 8
GGML_F32 = 0
ALIGN = 32

def lstr(s):
    b = s.encode()
    return struct.pack('<Q', len(b)) + b

kvs = [
    ('general.architecture', STRING, 'llama'),
    ('general.alignment', U32, ALIGN),
]
buf = bytearray()
buf += struct.pack('<I', 0x46554747)   # magic "GGUF"
buf += struct.pack('<I', 3)            # version
buf += struct.pack('<Q', 1)            # tensor_count
buf += struct.pack('<Q', len(kvs))     # kv_count
for key, typ, val in kvs:
    buf += lstr(key) + struct.pack('<I', typ)
    buf += lstr(val) if typ == STRING else struct.pack('<I', val)
buf += lstr('x.f32')
buf += struct.pack('<I', 1)            # n_dims
buf += struct.pack('<Q', 4)
buf += struct.pack('<I', GGML_F32)
buf += struct.pack('<Q', 0)            # tensor offset
while len(buf) % ALIGN:
    buf += b'\x00'
buf += struct.pack('<4f', 1.0, 2.0, 3.0, 4.0)
open(sys.argv[1], 'wb').write(buf)
PY

"$SERVER" --port "$PORT" >"$LOG" 2>&1 &
srv=$!
disown "$srv"   # no "Terminated" job notice when the trap kills it
trap 'kill $srv 2>/dev/null || true; rm -rf "$TMPDIR_"' EXIT

# The server prints this line only after it has the port, so a request
# never reaches another process that was listening there first.
for _ in $(seq 50); do
  grep -q "listening on http://.*:$PORT\$" "$LOG" && break
  sleep 0.1
done
if ! grep -q "listening on http://.*:$PORT\$" "$LOG"; then
  echo "FAIL: the server did not start on port $PORT"
  cat "$LOG"
  exit 1
fi

python3 - "$PORT" "$MODEL" << 'PY'
import json, socket, sys

port, model = int(sys.argv[1]), sys.argv[2]
body = json.dumps({"prompt": "hi", "model": model}).encode()
req = (b"POST /generate HTTP/1.1\r\nHost: 127.0.0.1\r\n"
       b"Content-Type: application/json\r\n"
       b"Content-Length: " + str(len(body)).encode() + b"\r\n"
       b"Connection: close\r\n\r\n" + body)

s = socket.create_connection(("127.0.0.1", port), timeout=5)
s.sendall(req)
buf = b""
while True:
    chunk = s.recv(4096)
    if not chunk:
        break
    buf += chunk
s.close()

text = buf.decode("utf-8", "replace")
datas = [ln[len("data: "):] for ln in text.split("\n") if ln.startswith("data: ")]
if not datas:
    print("FAIL: no SSE data lines in response:\n" + text)
    sys.exit(1)
for d in datas:
    try:
        json.loads(d)
    except ValueError as e:
        print(f"FAIL: data line is not valid JSON ({e}): {d}")
        sys.exit(1)
# Clients listen for the event by name, so the error must be in a `done` event.
events = [e.split("\n") for e in text.split("\r\n\r\n", 1)[1].split("\n\n") if e.strip()]
done = [json.loads(ln[len("data: "):]) for e in events if "event: done" in e
        for ln in e if ln.startswith("data: ")]
if len(done) != 1:
    print(f"FAIL: expected one done event, got {len(done)}:\n" + text)
    sys.exit(1)
done = done[0]
if done.get("reason") != "error" or not str(done.get("detail", "")).startswith("session_open: "):
    print(f"FAIL: expected an error done event from session_open, got {done!r}")
    sys.exit(1)
print(f"PASS: session_open error event is valid JSON: {datas[-1]}")
PY
rc=$?
if [ "$rc" -ne 0 ]; then
  echo "test_error_event_json: FAILED"
  cat "$LOG"
  exit 1
fi
echo "test_error_event_json: OK"
