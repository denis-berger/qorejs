#!/usr/bin/env bash
# TLS on both remote seams: with QOREJS_TLS_CERT + QOREJS_TLS_KEY the host binds
# a QSslServer (HttpServer.listenTls) and both seams speak wss. The client trusts
# a throwaway self-signed cert via QOREJS_TLS_INSECURE=1 (the CA-file path is the
# same option map, one key over).
# Skips cleanly when openssl is unavailable.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

command -v openssl >/dev/null 2>&1 || { echo "OK (skipped: no openssl)"; exit 0; }

dir=$(mktemp -d)
srv_log=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$dir" "$srv_log"; }
trap cleanup EXIT

openssl req -x509 -newkey rsa:2048 -nodes -keyout "$dir/key.pem" -out "$dir/cert.pem" \
    -days 1 -subj /CN=localhost >/dev/null 2>&1 || {
    echo "OK (skipped: openssl failed)"; exit 0; }

export QOREJS_TLS_CERT="$dir/cert.pem" QOREJS_TLS_KEY="$dir/key.pem"

wait_port() {
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}

# --- screen seam ---------------------------------------------------------------
: >"$srv_log"
"$BIN" --serve fixtures/serve-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port
grep -q '(wss)' "$srv_log" || { echo "FAIL: host did not bind TLS"; cat "$srv_log"; exit 1; }

out=$(QOREJS_TLS_INSECURE=1 "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || {
    echo "FAIL: wss client did not render"; echo "$out"; cat "$srv_log"; exit 1; }
printf '%s' "$out" | grep -q 'CLIENT_OK' || {
    echo "FAIL: wss session did not tear down"; echo "$out"; exit 1; }
echo "ok: screen seam over wss"

kill "$srv_pid" 2>/dev/null; srv_pid=""

# --- state seam ----------------------------------------------------------------
: >"$srv_log"
"$BIN" --serve-state ../../examples/device/device.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port
grep -q '(wss)' "$srv_log" || { echo "FAIL: state host did not bind TLS"; cat "$srv_log"; exit 1; }

out=$(QOREJS_TLS_INSECURE=1 QOREJS_CONNECT_TIMEOUT=5000 \
      "$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 ALL PASS' || {
    echo "FAIL: wss state client"; echo "$out"; cat "$srv_log"; exit 1; }
echo "ok: state seam over wss"

echo "OK"
