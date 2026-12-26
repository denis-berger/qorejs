#!/usr/bin/env bash
# requires: httpserver
# Per-principal log grant on the screen seam (plans/021-remote-authz.md §6 knob 3).
# The wire channel is opted in with QOREJS_SERVE_LOG; the principal's category
# grant (QOREJS_REMOTE_ACL JSON `log` field) then clamps what it may subscribe
# to. The served doc emits in category "authzdev"; admin (grant ["*"]) receives
# it, ops (grant ["ops.*"]) does not — over-deny is safe, under-deny is the leak.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

acl=$(mktemp /tmp/serve-authz-log-acl.XXXX.json)
cat >"$acl" <<'JSON'
{ "admin": {"token":"admtok","log":["*"]},
  "ops":   {"token":"opstok","log":["ops.*"]} }
JSON

srv_log=$(mktemp); srv_pid=""; port=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log" "$acl"; }
trap cleanup EXIT

start_host() {
    : >"$srv_log"
    QOREJS_SERVE_LOG=1 QOREJS_REMOTE_ACL="$acl" \
        "$BIN" --serve fixtures/serve-authz-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}
stop_host() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; srv_pid=""; }

# admin: unrestricted grant ⇒ the authzdev record arrives.
start_host
out=$("$BIN" fixtures/serve-authz-client.js "$port" admtok log 2>&1)
stop_host
printf '%s\n' "$out" | grep -q '^LOG_FRAME AUTHZDEV_SAYS' || { echo "FAIL: admin did not receive granted log"; echo "$out"; exit 1; }

# ops: grant is ops.* only ⇒ authzdev is clamped off.
start_host
out=$("$BIN" fixtures/serve-authz-client.js "$port" opstok log 2>&1)
stop_host
printf '%s\n' "$out" | grep -q '^NO_LOG$' || { echo "FAIL: ops received an ungranted category (leak)"; echo "$out"; exit 1; }

echo "OK"
