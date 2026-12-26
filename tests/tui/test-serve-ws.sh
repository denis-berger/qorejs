#!/usr/bin/env bash
# requires: httpserver
# End-to-end test for `qorejs --serve` on its DEFAULT (WebSocket) transport: no
# scheme in the address means ws, a Qore.HttpServer endpoint at /screen where a
# binary message carries the tty stream. Drives it with a scripted ws peer
# (fixtures/serve-ws-client.js) and asserts the served Screen rendered its marker
# and the session tore down on a round-tripped keystroke.
# See test-serve-remote-ui.sh for the same run over the lean tcp:// transport.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

# No scheme -> ws (the default). Ephemeral port; the host prints it.
"$BIN" --serve fixtures/serve-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

grep -q '(ws)' "$srv_log" || { echo "FAIL: host did not choose the ws transport"; cat "$srv_log"; exit 1; }

out=$("$BIN" fixtures/serve-ws-client.js "$port" 2>&1)

printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || { echo "FAIL: marker not rendered"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'CLIENT_OK'       || { echo "FAIL: session did not tear down"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'            && { echo "FAIL: client assertion (see above)"; echo "$out"; exit 1; }

# A client whose handshake takes longer than the second after which a silent peer
# counts as telnet (review finding R9-18). Over ws there is no telnet.
out=$(QOREJS_TEST_DELAY=1300 "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_OK' || { echo "FAIL: a slow client is not served"; echo "$out"; exit 1; }

echo "OK"
