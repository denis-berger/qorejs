#!/usr/bin/env bash
# requires: httpserver
# Per-peer LOG authorization (plans/021-remote-authz.md §4.4): a principal's
# category grant CLAMPS its logfilter, so a peer cannot widen its subscription
# beyond what its role was granted. The device emits a "qml" heartbeat; an
# empty-grant principal (ro) receives nothing despite asking for it, a ["*"]
# principal (admin) receives it. Uses QOREJS_REMOTE_ACL (JSON) because the env
# form cannot express per-principal log grants.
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

# A grant glob's "." is a LITERAL, not a regex any-char: the "narrow" principal is
# granted "dev.net" and the device also logs in "devXnet". Subscribing to that
# near-miss category must be clamped off — an unescaped "." made the grant cover
# it, which is an over-grant (the leak direction).
out=$(QOREJS_CONNECT_TIMEOUT=8000 "$BIN" rung5-authz-log.js "127.0.0.1:$port" \
        none narrowT '{"devXnet":"dbg"}' 2>&1)
echo "$out" | grep -q 'RUNG5 AUTHZ-LOG ALL PASS' \
    || { echo "FAIL: grant 'dev.net' must not cover category 'devXnet'"; echo "$out"; exit 1; }
echo "ok: a grant glob's '.' does not match an arbitrary character"

echo "OK"
