#!/usr/bin/env bash
# Full interactive loopback for the remote seam AS BINARY MODES: a `qorejs --serve`
# host and a `qorejs --remote-ui` client (the only test that drives runRemoteUi +
# LocalTerminal + the handshake end-to-end). The client runs under a PTY (real
# tty, so LocalTerminal grabs it); we feed a 'q' which round-trips to the served
# Screen, whose `done` tears the session down and disconnects the client.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

srv_log=$(mktemp)
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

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

# Feed 'q' once the client has had time to connect + render (loopback is fast;
# 1.2 s is generous). script forwards its stdin to the child's pty.
out=$( (sleep 1.2; printf 'q'; sleep 0.6) \
       | timeout 8 script -qc "$BIN --remote-ui 127.0.0.1:$port" /dev/null 2>&1 )
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

# Client rendered the served Screen's marker locally...
printf '%s' "$clean" | grep -q 'SERVE_MARK' || { echo "FAIL: client did not render remote Screen"; echo "$clean"; exit 1; }
# ...and the 'q' round-tripped, so the host tore the session down...
grep -q 'session ended (quit)' "$srv_log" || { echo "FAIL: round-trip did not reach the host"; cat "$srv_log"; exit 1; }
# ...and the client restored its terminal on the resulting disconnect.
printf '%s' "$clean" | grep -q 'disconnected' || { echo "FAIL: client did not restore on disconnect"; echo "$clean"; exit 1; }

echo "OK"
