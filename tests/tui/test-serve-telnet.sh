#!/usr/bin/env bash
# requires: network
# --serve over tcp:// serving a STOCK telnet client: the Screen's default
# AutoTty sees IAC as the first inbound byte and picks TelnetTty; negotiation
# is answered, the Screen renders at the NAWS size, 'q' ends the session. The
# qorejs framed stream on the same port is test-serve-remote-ui.sh's job.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

"$BIN" --serve fixtures/serve-app.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

out=$("$BIN" fixtures/serve-client-telnet.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'TELNET_CLIENT_OK' || { echo "FAIL: telnet client never rendered"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'TELNET_CLOSED'   || { echo "FAIL: session did not end cleanly"; echo "$out"; exit 1; }

for _ in $(seq 1 40); do
    grep -q 'session ended' "$srv_log" && break
    sleep 0.05
done
grep -q 'session ended (quit)' "$srv_log" || { echo "FAIL: session not torn down by done"; cat "$srv_log"; exit 1; }

echo "OK"
