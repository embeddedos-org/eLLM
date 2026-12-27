#!/bin/bash
# `eosllm-cli --metadata` must print valid JSON whatever the model path and
# the metadata strings contain.
#
# The path and every string value used to be printed with "%s", so a
# general.name holding a quote ended the string early (and could add keys
# of its own), and a path holding a backslash (every Windows path) was an
# invalid escape.
#
# Writes a tiny GGUF whose general.name holds a quote, a backslash, a
# newline, a raw 0x01 byte and non-ASCII text, stores it under a directory
# whose name holds a backslash and a quote, runs --metadata and checks the
# output parses and both values round-trip exactly. general.architecture
# holds bytes that are not UTF-8: each must come out as U+FFFD, with the
# valid text around it unchanged.
# Exits non-zero on any mismatch.
set -euo pipefail
cd "$(dirname "$0")/../.."

CLI=${EOSLLM_CLI:-tools/eosllm-cli/eosllm-cli}
TMPDIR_=$(mktemp -d -t eosllm_meta_escape.XXXXXX)
trap 'rm -rf "$TMPDIR_"' EXIT

MODEL_DIR="$TMPDIR_/dir\\with\"odd"
mkdir -p "$MODEL_DIR"
MODEL="$MODEL_DIR/m.gguf"

python3 - "$MODEL" << 'PY'
import struct, sys

U32, STRING = 4, 8
GGML_F32 = 0
ALIGN = 32
NAME = 'evil"},"x":"y \\ line\nbreak \x01 caf\u00e9'
# Latin-1 e-acute, overlong '/', a surrogate, past U+10FFFF, valid 2-, 3-
# and 4-byte text, and a sequence cut off by the end of the string.
ARCH = (b'a\xe9b \xc0\xaf \xed\xa0\x80 \xf4\x90\x80\x80 '
        + '\u00e9\u20ac\U0001f600'.encode() + b' \xe2\x82')

def lstr(s):
    b = s if isinstance(s, bytes) else s.encode()
    return struct.pack('<Q', len(b)) + b

kvs = [
    ('general.architecture', STRING, ARCH),
    ('general.name', STRING, NAME),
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

OUT="$TMPDIR_/meta.json"
"$CLI" --metadata "$MODEL" > "$OUT"

python3 - "$OUT" "$MODEL" << 'PY'
import json, sys
raw = open(sys.argv[1], 'rb').read()
try:
    doc = json.loads(raw.decode('utf-8'))
except ValueError as e:  # not UTF-8, or not JSON
    print(f"FAIL: --metadata output is not valid JSON ({e}):\n{raw}")
    sys.exit(1)
want_name = 'evil"},"x":"y \\ line\nbreak \x01 caf\u00e9'
fail = 0
if doc.get("path") != sys.argv[2]:
    print(f"FAIL: path {doc.get('path')!r} != {sys.argv[2]!r}"); fail = 1
meta = doc.get("metadata", {})
if meta.get("general.name") != want_name:
    print(f"FAIL: general.name {meta.get('general.name')!r} != {want_name!r}"); fail = 1
if "x" in meta or "x" in doc:
    print("FAIL: metadata value injected a key"); fail = 1
bad = '\ufffd'
want_arch = f'a{bad}b {bad * 2} {bad * 3} {bad * 4} \u00e9\u20ac\U0001f600 {bad * 2}'
if meta.get("general.architecture") != want_arch:
    print(f"FAIL: general.architecture {meta.get('general.architecture')!r}"); fail = 1
if fail:
    sys.exit(1)
print("PASS: --metadata escapes the path and string values")
PY
