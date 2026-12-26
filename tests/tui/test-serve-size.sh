#!/usr/bin/env bash
# requires: network
# A client of --serve names its window size, and nothing keeps it from naming
# 65536 x 65536 (review finding R9-2): the host wrote outside its cell buffer or
# ran out of memory and died, with the sessions of all other clients. The size is
# bounded now, and the host goes on serving.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve fixtures/serve-size-app.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

python3 - "$port" <<'PY' || { echo "--- host ---"; cat "$srv_log"; exit 1; }
import json, socket, struct, sys, time

port = int(sys.argv[1])

def frame(kind, cols, rows):
    body = json.dumps({"cols": cols, "rows": rows, "tier": "16"}).encode()
    return bytes([kind]) + struct.pack(">I", len(body)) + body

def shows(sock, text):
    seen, end = b"", time.time() + 4
    sock.settimeout(4)
    while text not in seen and time.time() < end:
        try:
            more = sock.recv(1 << 20)
        except OSError:
            break
        if not more:
            break
        seen += more
    return text in seen

def check(what, ok):
    if not ok:
        print("FAIL:", what)
        sys.exit(1)

other = socket.create_connection(("127.0.0.1", port))
other.sendall(frame(3, 80, 24))
check("80x24 client is served", shows(other, b"<80x24>"))

for cols, rows in ((65536, 65536), (40000, 60000), (30000, 30000), (2147483647, 2)):
    big = socket.create_connection(("127.0.0.1", port))
    big.sendall(frame(3, cols, rows))
    want = b"<%dx%d>" % (min(cols, 1000), min(rows, 500))
    check("%dx%d is bounded" % (cols, rows), shows(big, want))
    big.close()

# A resize of a running screen, and the client that was there before.
other.sendall(frame(2, 65536, 65536))
check("a resize to 65536x65536 is bounded", shows(other, b"<1000x500>"))
PY

kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: the host died"; cat "$srv_log"; exit 1; }
echo "OK"
