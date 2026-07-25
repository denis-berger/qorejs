#!/usr/bin/env bash
# §10.14 version guard for the rung-5 state seam: a client whose proxies were
# codegenned from device v1 must refuse to keep running once it reconnects to a
# device whose InterfaceDesc changed (the proxy types are already compiled and
# cannot be regenerated in place). Sequence: serve device.qml, run the client,
# kill the server, restart it on the SAME port with fixtures/device-v2.qml (one
# extra property -> different hash), let the client reconnect.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
CLIENT="../../examples/device/remote-state.js"
DEVICE="../../examples/device/device.qml"
SERVE="../../examples/device/serve-state.js"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

wait_port() {   # <log> <pid> -> echoes the bound port
    local log="$1" pid="$2" port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }
    echo "$port"
}

# --- v1 on an ephemeral port ---
log1="$tmpd/v1.log"
"$BIN" "$SERVE" "$DEVICE" 127.0.0.1:0 >"$log1" 2>&1 &
pid1=$!; pids="$pids $pid1"
port=$(wait_port "$log1" "$pid1")

cerr="$tmpd/client.err"
"$BIN" "$CLIENT" "127.0.0.1:$port" fixtures/rung5-guard.qml 2>"$cerr" &
cli=$!; pids="$pids $cli"
sleep 2                          # let state stream so the fixture arms

# --- v2 on the same port ---
kill "$pid1" 2>/dev/null; wait "$pid1" 2>/dev/null
log2="$tmpd/v2.log"
"$BIN" "$SERVE" fixtures/device-v2.qml "127.0.0.1:$port" >"$log2" 2>&1 &
pid2=$!; pids="$pids $pid2"
wait_port "$log2" "$pid2" >/dev/null

wait "$cli" 2>/dev/null
status=$?

grep -q 'RUNG5_GUARD_OK' "$cerr" || { echo "FAIL: version guard"; cat "$cerr"; exit 1; }
grep -q 'interface changed' "$cerr" || { echo "FAIL: no interface-changed message"; cat "$cerr"; exit 1; }
[ "$status" -eq 0 ] || { echo "FAIL: client exited $status"; cat "$cerr"; exit 1; }

echo "OK"
