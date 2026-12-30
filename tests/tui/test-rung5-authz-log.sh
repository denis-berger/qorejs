#!/usr/bin/env bash
# requires: httpserver
# How much of the device's log a login gets, whatever it asks for (plans/021-remote-authz.md §4.4):
# nothing for `ro`, all for `admin`. By QOREJS_REMOTE_ACL, as the short form has no place for it.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="fixtures/device-authz-log.qml"

srv_log=$(mktemp)
acl=$(mktemp)
cat >"$acl" <<'JSON'
{ "admin":  { "token": "s3cr3t", "log": ["*"] },
  "narrow": { "token": "narrowT", "log": ["dev.net"] },
  "ro":     { "token": "public" } }
JSON

cleanup() {
    [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null
    rm -f "$srv_log" "$acl"
}
trap cleanup EXIT

QOREJS_REMOTE_ACL="$acl" "$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# ro (empty grant) asks for the heartbeat category and must still get nothing.
out=$(QOREJS_CONNECT_TIMEOUT=8000 "$BIN" rung5-authz-log.js "127.0.0.1:$port" none public 2>&1)
echo "$out" | grep -q 'RUNG5 AUTHZ-LOG ALL PASS' || { echo "FAIL: ro log clamp"; echo "$out"; exit 1; }
echo "ok: empty-grant principal receives no log frames"

# admin (grant ["*"]) receives the heartbeats.
out=$(QOREJS_CONNECT_TIMEOUT=8000 "$BIN" rung5-authz-log.js "127.0.0.1:$port" some s3cr3t 2>&1)
echo "$out" | grep -q 'RUNG5 AUTHZ-LOG ALL PASS' || { echo "FAIL: admin log grant"; echo "$out"; exit 1; }
echo "ok: full-grant principal receives log frames"

# "narrow" may see "dev.net", and asks for "devXnet": a dot in the rule is only a dot.
out=$(QOREJS_CONNECT_TIMEOUT=8000 "$BIN" rung5-authz-log.js "127.0.0.1:$port" \
        none narrowT '{"devXnet":"dbg"}' 2>&1)
echo "$out" | grep -q 'RUNG5 AUTHZ-LOG ALL PASS' \
    || { echo "FAIL: grant 'dev.net' must not cover category 'devXnet'"; echo "$out"; exit 1; }
echo "ok: a grant glob's '.' does not match an arbitrary character"

echo "OK"
