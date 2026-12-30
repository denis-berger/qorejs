#!/usr/bin/env bash
# requires: httpserver
# Several clients of one device (plans/009-tui-remote.md §10.5):
#   1. two at once
#   2. one is killed, the other goes on
#   3. the device serves another one after that
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"

tmpd=$(mktemp -d)
srv_log="$tmpd/serve.log"
cleanup() {
    [ -n "${a_pid:-}" ] && kill "$a_pid" 2>/dev/null
    [ -n "${b_pid:-}" ] && kill "$b_pid" 2>/dev/null
    [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null
    rm -rf "$tmpd"
}
trap cleanup EXIT

"$BIN" --serve-state "$DEVICE" 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# --- 1) two concurrent proxy clients -------------------------------------
"$BIN" --remote-state "127.0.0.1:$port" rung5-check-concurrent.qml >"$tmpd/a.log" 2>&1 &
a_pid=$!
"$BIN" --remote-state "127.0.0.1:$port" rung5-check-concurrent.qml >"$tmpd/b.log" 2>&1 &
b_pid=$!

wait "$a_pid"; a_rc=$?; a_pid=""
wait "$b_pid"; b_rc=$?; b_pid=""
[ "$a_rc" -eq 0 ] || { echo "FAIL: client A exited $a_rc"; cat "$tmpd/a.log"; exit 1; }
[ "$b_rc" -eq 0 ] || { echo "FAIL: client B exited $b_rc"; cat "$tmpd/b.log"; exit 1; }
grep -q 'RUNG5 ALL PASS' "$tmpd/a.log" || { echo "FAIL: client A incomplete"; cat "$tmpd/a.log"; exit 1; }
grep -q 'RUNG5 ALL PASS' "$tmpd/b.log" || { echo "FAIL: client B incomplete"; cat "$tmpd/b.log"; exit 1; }

# The device must have seen two peers at once, not two in sequence.
grep -q 'peer 2 connected .* 2 now' "$srv_log" \
    || { echo "FAIL: device never held two peers at once"; cat "$srv_log"; exit 1; }

# --- 2) a peer killed WITHOUT a close frame must not take the others down --
"$BIN" rung5-acl.js "127.0.0.1:$port" 9000 >"$tmpd/hostile.log" 2>&1 &
a_pid=$!
for _ in $(seq 1 100); do
    grep -q 'RUNG5 ACL ALL PASS' "$tmpd/hostile.log" && break
    kill -0 "$a_pid" 2>/dev/null || break
    sleep 0.05
done
grep -q 'RUNG5 ACL ALL PASS' "$tmpd/hostile.log" \
    || { echo "FAIL: hostile peer never got going"; cat "$tmpd/hostile.log"; exit 1; }

kill -9 "$a_pid" 2>/dev/null; wait "$a_pid" 2>/dev/null; a_pid=""

# Device still serving? A client run entirely AFTER the hard kill exercises the
# post-drop state (this is where the wedge used to show: frames stop entirely).
after=$("$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
printf '%s' "$after" | grep -q 'RUNG5 ALL PASS' \
    || { echo "FAIL: device unusable after a peer died without closing"; echo "$after"; cat "$srv_log"; exit 1; }

# --- 3) device health ------------------------------------------------------
kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: device process died"; cat "$srv_log"; exit 1; }
grep -q 'peer .* gone' "$srv_log" || { echo "FAIL: device never retired a peer"; cat "$srv_log"; exit 1; }

echo "OK"
