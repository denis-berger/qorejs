#!/usr/bin/env bash
# requires: httpserver
# Offline start for --remote-state (plans/027-wui-local-home.md §4): with
# QOREJS_DEVICE_CACHE set, a connect caches the device's interface; a later
# start with the device DOWN loads the app at once (Remote.connected false,
# zero values) and goes live when the device appears. A device whose interface
# changed trips the §10.14 guard and refreshes the cache. Without the cache the
# old contract holds: an unreachable device exits nonzero.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"
FIX="fixtures/rung5-offline.qml"

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT
export QOREJS_DEVICE_CACHE="$tmpd/cache"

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
wait_marker() { # <file> <marker> <pid>
    for _ in $(seq 1 100); do
        grep -q "$2" "$1" && return 0
        kill -0 "$3" 2>/dev/null || return 1
        sleep 0.05
    done
    return 1
}
serve() {       # <device> <port> <log> -> sets spid
    "$BIN" --serve-state "$1" "127.0.0.1:$2" >"$3" 2>&1 &
    spid=$!; pids="$pids $spid"
}

# --- 1. prime: a normal connect writes the cache ---
serve "$DEVICE" 0 "$tmpd/s1.log"
port=$(wait_port "$tmpd/s1.log" "$spid")
QOREJS_OFFLINE_MODE=prime "$BIN" --remote-state "127.0.0.1:$port" "$FIX" 2>"$tmpd/c1.err"
st=$?
grep -q OFFLINE_PRIME_OK "$tmpd/c1.err" && [ $st -eq 0 ] || { echo "FAIL: prime"; cat "$tmpd/c1.err"; exit 1; }
cache=$(ls "$QOREJS_DEVICE_CACHE"/*.json 2>/dev/null | head -1)
[ -n "$cache" ] || { echo "FAIL: no cache file written"; ls -la "$tmpd"; exit 1; }
hash1=$(sed -n 's/.*"hash":"\([^"]*\)".*/\1/p' "$cache")
kill "$spid"; wait "$spid" 2>/dev/null

# --- 2. offline start, device comes up later ---
QOREJS_OFFLINE_MODE=offline "$BIN" --remote-state "127.0.0.1:$port" "$FIX" 2>"$tmpd/c2.err" &
cli=$!; pids="$pids $cli"
wait_marker "$tmpd/c2.err" OFFLINE_START_OK "$cli" || { echo "FAIL: app did not start offline"; cat "$tmpd/c2.err"; exit 1; }
sleep 0.5                               # a few failed reconnects first
serve "$DEVICE" "$port" "$tmpd/s2.log"
wait_port "$tmpd/s2.log" "$spid" >/dev/null
wait "$cli"; st=$?
grep -q OFFLINE_LIVE_OK "$tmpd/c2.err" && [ $st -eq 0 ] || { echo "FAIL: offline -> live (exit $st)"; cat "$tmpd/c2.err"; exit 1; }
kill "$spid"; wait "$spid" 2>/dev/null

# --- 3. stale cache: the device's interface changed ---
QOREJS_OFFLINE_MODE=stale "$BIN" --remote-state "127.0.0.1:$port" "$FIX" 2>"$tmpd/c3.err" &
cli=$!; pids="$pids $cli"
wait_marker "$tmpd/c3.err" OFFLINE_START_OK "$cli" || { echo "FAIL: stale: no offline start"; cat "$tmpd/c3.err"; exit 1; }
serve fixtures/device-v2.qml "$port" "$tmpd/s3.log"
wait_port "$tmpd/s3.log" "$spid" >/dev/null
wait "$cli"; st=$?
grep -q OFFLINE_STALE_OK "$tmpd/c3.err" && [ $st -eq 0 ] || { echo "FAIL: stale guard (exit $st)"; cat "$tmpd/c3.err"; exit 1; }
hash2=$(sed -n 's/.*"hash":"\([^"]*\)".*/\1/p' "$cache")
[ -n "$hash2" ] && [ "$hash2" != "$hash1" ] || { echo "FAIL: cache not refreshed ($hash1 -> $hash2)"; exit 1; }
kill "$spid"; wait "$spid" 2>/dev/null

# --- 4. no cache: unreachable device still exits nonzero ---
QOREJS_DEVICE_CACHE= QOREJS_CONNECT_TIMEOUT=2000 \
    "$BIN" --remote-state "127.0.0.1:$port" "$FIX" >"$tmpd/c4.out" 2>&1
st=$?
[ $st -ne 0 ] && grep -q 'cannot reach device' "$tmpd/c4.out" || { echo "FAIL: no-cache contract (exit $st)"; cat "$tmpd/c4.out"; exit 1; }

# --- 5. corrupt cache: ignored with a warning, falls back to connect-or-exit ---
echo '{not json' >"$cache"
QOREJS_CONNECT_TIMEOUT=2000 "$BIN" --remote-state "127.0.0.1:$port" "$FIX" >"$tmpd/c5.out" 2>&1
st=$?
[ $st -ne 0 ] && grep -q 'unreadable interface cache' "$tmpd/c5.out" || { echo "FAIL: corrupt cache (exit $st)"; cat "$tmpd/c5.out"; exit 1; }

# --- 6. offline start over wss: retries must keep the TLS options ---
# Remote.reconnect() once re-opened without the first connect's options, so a
# self-signed device (trusted via QOREJS_TLS_INSECURE) never came back.
if command -v openssl >/dev/null 2>&1 &&
   openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmpd/key.pem" -out "$tmpd/cert.pem" \
       -days 1 -subj /CN=localhost >/dev/null 2>&1; then
    tserve() {  # <port> <log> -> sets spid
        QOREJS_TLS_CERT="$tmpd/cert.pem" QOREJS_TLS_KEY="$tmpd/key.pem" \
            "$BIN" --serve-state "$DEVICE" "127.0.0.1:$1" >"$2" 2>&1 &
        spid=$!; pids="$pids $spid"
    }
    export QOREJS_TLS_INSECURE=1
    tserve 0 "$tmpd/s6.log"
    tport=$(wait_port "$tmpd/s6.log" "$spid")
    QOREJS_OFFLINE_MODE=prime "$BIN" --remote-state "127.0.0.1:$tport" "$FIX" 2>"$tmpd/c6.err" ||
        { echo "FAIL: wss prime"; cat "$tmpd/c6.err"; exit 1; }
    kill "$spid"; wait "$spid" 2>/dev/null
    QOREJS_OFFLINE_MODE=offline "$BIN" --remote-state "127.0.0.1:$tport" "$FIX" 2>"$tmpd/c7.err" &
    cli=$!; pids="$pids $cli"
    wait_marker "$tmpd/c7.err" OFFLINE_START_OK "$cli" || { echo "FAIL: wss offline start"; cat "$tmpd/c7.err"; exit 1; }
    sleep 0.5
    tserve "$tport" "$tmpd/s7.log"
    wait_port "$tmpd/s7.log" "$spid" >/dev/null
    wait "$cli"; st=$?
    grep -q OFFLINE_LIVE_OK "$tmpd/c7.err" && [ $st -eq 0 ] ||
        { echo "FAIL: wss offline -> live (exit $st)"; cat "$tmpd/c7.err"; exit 1; }
    unset QOREJS_TLS_INSECURE
else
    echo "(wss phase skipped: no openssl)"
fi

echo "OK"
