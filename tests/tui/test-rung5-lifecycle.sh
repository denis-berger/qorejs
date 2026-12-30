#!/usr/bin/env bash
# requires: httpserver
# The less happy ways between a device and its app:
#   on the wire     fixtures/rung5-wire.js: types, arguments, errors, readonly, connecting again
#   client gone     the device goes on without an error
#   device gone     the values stay (rung5-freeze.qml), a call that waits fails (rung5-pending.qml)
#   no device       the client ends with an error
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
CLIENT="--remote-state"
DEVICE="../../examples/device/device.qml"
SERVE="--serve-state"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

# Start a server script on an ephemeral loopback port; echoes "pid:port".
# Args after the log file are the qorejs command line (script + its args); the
# trailing host:port (127.0.0.1:0 for an ephemeral port) is appended here.
start_server() {
    local log="$1"; shift
    "$BIN" "$@" 127.0.0.1:0 >"$log" 2>&1 &
    local pid=$!   # runs in $(...): caller must add pid to $pids
    local port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$log"; exit 1; }
    echo "$pid:$port"
}

# --- wire behaviors + disconnect cleanup (#1..#7, #9, #11, #2) ---
slog="$tmpd/serve1.log"
sp=$(start_server "$slog" "$SERVE" "$DEVICE"); spid=${sp%:*}; sport=${sp#*:}; pids="$pids $spid"

wout=$("$BIN" fixtures/rung5-wire.js "127.0.0.1:$sport" 2>&1)
printf '%s' "$wout" | grep -q 'RUNG5_WIRE_OK' || { echo "FAIL: wire behaviors"; echo "$wout"; exit 1; }

# #1 disconnect cleanup: after the client left, the device keeps ticking; the
# server must NOT throw (the streaming handlers were disconnected on close).
sleep 1.2
if grep -q 'TypeError' "$slog"; then echo "FAIL: server threw after disconnect"; grep 'TypeError' "$slog" | head; exit 1; fi
kill -0 "$spid" 2>/dev/null || { echo "FAIL: server died after disconnect"; exit 1; }
kill "$spid" 2>/dev/null

# --- freeze on disconnect (#8) ---
flog="$tmpd/serve2.log"
fp=$(start_server "$flog" "$SERVE" "$DEVICE"); fpid=${fp%:*}; fport=${fp#*:}; pids="$pids $fpid"

ferr="$tmpd/freeze.err"
"$BIN" "$CLIENT" "127.0.0.1:$fport" fixtures/rung5-freeze.qml 2>"$ferr" &
fcli=$!; pids="$pids $fcli"
sleep 2.5                     # let the client arm on streamed data
kill "$fpid" 2>/dev/null      # drop the link
wait "$fcli" 2>/dev/null
grep -q 'RUNG5_FREEZE_OK' "$ferr" || { echo "FAIL: freeze on disconnect"; cat "$ferr"; exit 1; }

# --- pending call rejects on disconnect (Remote._failPending) ---
hlog="$tmpd/hang.log"
hp=$(start_server "$hlog" fixtures/rung5-hang-server.js); hpid=${hp%:*}; hport=${hp#*:}; pids="$pids $hpid"

perr="$tmpd/pending.err"
"$BIN" "$CLIENT" "127.0.0.1:$hport" fixtures/rung5-pending.qml 2>"$perr"
grep -q 'RUNG5_PENDING_OK' "$perr" || { echo "FAIL: pending-call reject on disconnect"; cat "$perr"; exit 1; }

# --- bad port (#10) ---
# Without a device there are no types, so nothing to show: it ends with an error.
berr="$tmpd/badport.err"
QOREJS_CONNECT_TIMEOUT=3000 "$BIN" "$CLIENT" 127.0.0.1:1 fixtures/rung5-freeze.qml >"$berr" 2>&1
bstatus=$?
[ "$bstatus" -ne 0 ] || { echo "FAIL: bad port exited 0"; cat "$berr"; exit 1; }
grep -q 'cannot reach device' "$berr" || { echo "FAIL: bad port message"; cat "$berr"; exit 1; }

echo "OK"
