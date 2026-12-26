#!/usr/bin/env bash
# requires: network
# `qorejs --serve` gives every connection its OWN engine
# (plans/011-tui-terminal-abstraction.md §7.3). Two peers overlap on one host; the
# served document bumps an engine-global counter and renders it, so each client
# must see SEQ=1. Under the old shared-engine host the second client saw SEQ=2.
# Also asserts the host survives both sessions ending.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp); a_log=$(mktemp)
cleanup() {
    [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null
    [ -n "${a_pid:-}" ] && kill "$a_pid" 2>/dev/null
    rm -f "$srv_log" "$a_log"
}
trap cleanup EXIT

"$BIN" --serve fixtures/serve-isolated.qml tcp://127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# Client A holds its session open while client B connects and finishes.
"$BIN" fixtures/serve-seq-client.js "$port" 2500 >"$a_log" 2>&1 &
a_pid=$!
for _ in $(seq 1 60); do
    grep -q 'CLIENT_SEQ=' "$a_log" && break
    sleep 0.05
done
grep -q 'CLIENT_SEQ=1' "$a_log" || { echo "FAIL: client A"; cat "$a_log"; exit 1; }

b_out=$("$BIN" fixtures/serve-seq-client.js "$port" 200 2>&1)
printf '%s' "$b_out" | grep -q 'CLIENT_SEQ=1' || {
    echo "FAIL: client B saw a shared engine (expected SEQ=1)"; echo "$b_out"; exit 1; }

wait "$a_pid" 2>/dev/null; a_pid=""
grep -q 'CLIENT_SEQ=1' "$a_log" || { echo "FAIL: client A result lost"; cat "$a_log"; exit 1; }

# Both sessions ended; the host must still be listening.
sleep 0.2
kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: host exited with its sessions"; cat "$srv_log"; exit 1; }
[ "$(grep -c 'session ended' "$srv_log")" -ge 2 ] || {
    echo "FAIL: expected two session teardowns"; cat "$srv_log"; exit 1; }

echo "OK"
