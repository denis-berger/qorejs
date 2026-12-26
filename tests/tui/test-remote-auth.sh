#!/usr/bin/env bash
# requires: httpserver
# Auth on both remote seams: with QOREJS_REMOTE_TOKEN set on the host, an
# upgrade without the matching `Authorization: Bearer` header is refused — the
# peer never reaches a Session (screen seam) or the device metaobject (state
# seam). A peer carrying the right token works exactly as before.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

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
QOREJS_REMOTE_TOKEN=letmein "$BIN" --serve fixtures/serve-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port

# no token -> refused: the scripted peer never sees the marker and times out.
out=$(QOREJS_REMOTE_TOKEN= "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' && {
    echo "FAIL: screen seam served an unauthenticated peer"; echo "$out"; exit 1; }
grep -q 'refused upgrade' "$srv_log" || {
    echo "FAIL: host did not report the refusal"; cat "$srv_log"; exit 1; }
echo "ok: screen seam refuses a peer with no token"

# right token -> normal service (the fixture sends the header when the env names
# a token).
out=$(QOREJS_REMOTE_TOKEN=letmein "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || {
    echo "FAIL: authenticated peer was not served"; echo "$out"; exit 1; }
echo "ok: screen seam serves a peer with the right token"

# A token-holding BROWSER peer (one that sends an Origin) is served when no
# allow-list is configured: an empty QOREJS_ALLOW_ORIGIN means "this knob is not
# in use", not "deny every Origin". The token is what authorizes, and a
# third-party page cannot forge it (the WebSocket API cannot set headers).
out=$(QOREJS_REMOTE_TOKEN=letmein QOREJS_TEST_ORIGIN=https://ui.example \
      "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || {
    echo "FAIL: token-only host refused a peer that sent an Origin"; echo "$out"; exit 1; }
echo "ok: token-only host ignores Origin"

kill "$srv_pid" 2>/dev/null; srv_pid=""

# --- origin allow-list ----------------------------------------------------------
: >"$srv_log"
QOREJS_ALLOW_ORIGIN=https://ui.example "$BIN" --serve fixtures/serve-app.qml 127.0.0.1:0 \
    >"$srv_log" 2>&1 &
srv_pid=$!
wait_port

# A listed Origin gets in.
out=$(QOREJS_REMOTE_TOKEN= QOREJS_TEST_ORIGIN=https://ui.example \
      "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' || {
    echo "FAIL: listed origin refused"; echo "$out"; exit 1; }
echo "ok: listed origin served"

# An unlisted one does not.
out=$(QOREJS_REMOTE_TOKEN= QOREJS_TEST_ORIGIN=https://evil.example \
      "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' && {
    echo "FAIL: unlisted origin served"; echo "$out"; exit 1; }
echo "ok: unlisted origin refused"

# And neither does a peer that simply omits the header — with the list as the
# ONLY gate, that would otherwise bypass it entirely.
out=$(QOREJS_REMOTE_TOKEN= QOREJS_TEST_ORIGIN= \
      "$BIN" fixtures/serve-ws-client.js "$port" 2>&1)
printf '%s' "$out" | grep -q 'CLIENT_SAW_MARK' && {
    echo "FAIL: missing origin bypassed the allow-list"; echo "$out"; exit 1; }
echo "ok: missing origin refused when the list is the only gate"

kill "$srv_pid" 2>/dev/null; srv_pid=""

# --- state seam ----------------------------------------------------------------
: >"$srv_log"
QOREJS_REMOTE_TOKEN=letmein "$BIN" --serve-state ../../examples/device/device.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
wait_port

out=$(QOREJS_CONNECT_TIMEOUT=2000 "$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
rc=$?
[ "$rc" -ne 0 ] || { echo "FAIL: state seam admitted an unauthenticated client"; echo "$out"; exit 1; }
echo "ok: state seam refuses a client with no token"

out=$(QOREJS_REMOTE_TOKEN=letmein QOREJS_CONNECT_TIMEOUT=4000 \
      "$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 ALL PASS' || {
    echo "FAIL: authenticated client failed"; echo "$out"; exit 1; }
echo "ok: state seam serves a client with the right token"

echo "OK"
