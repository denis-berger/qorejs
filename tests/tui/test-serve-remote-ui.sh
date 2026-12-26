#!/usr/bin/env bash
# requires: network
# End-to-end test for the `qorejs --serve` binary mode: launch a --serve host on
# an ephemeral loopback port, drive it with a scripted peer (fixtures/serve-client.js),
# and assert the served Screen rendered its marker and the session tore down on
# a round-tripped keystroke. Covers the first-class --serve flag (embedded
# serve-host.js) end-to-end. See also test-tui-streamtty*.sh for the lower StreamTty layer.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

# Serve on an ephemeral port (host prints the chosen port); non-interactive
# stdout is fine for the server (it never grabs a terminal).
"$BIN" --serve fixtures/serve-app.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

# Wait (up to ~3s) for the "serving ... on 127.0.0.1:<port>" line.
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

out=$("$BIN" fixtures/serve-client.js "$port" 2>&1)

printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || { echo "FAIL: marker not rendered"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'CLIENT_OK'       || { echo "FAIL: session did not tear down"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'            && { echo "FAIL: client assertion (see above)"; echo "$out"; exit 1; }

echo "OK"
