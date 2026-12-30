#!/usr/bin/env bash
# requires: httpserver
# What a device must refuse (rung5-acl.js, plans/009-tui-remote.md §10.7), and that another client is
# served while such a one is connected (§10.5).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"

srv_log=$(mktemp)
acl_log=$(mktemp)
cleanup() {
    [ -n "${acl_pid:-}" ] && kill "$acl_pid" 2>/dev/null
    [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null
    rm -f "$srv_log" "$acl_log"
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

# 1) the raw client runs its checks, then HOLDS the socket for 4s.
"$BIN" rung5-acl.js "127.0.0.1:$port" 4000 >"$acl_log" 2>&1 &
acl_pid=$!

for _ in $(seq 1 100); do
    grep -q 'RUNG5 ACL ALL PASS' "$acl_log" && break
    grep -q 'RUNG5 ACL FAILED\|^FAIL' "$acl_log" && { echo "FAIL: ACL checks"; cat "$acl_log"; exit 1; }
    kill -0 "$acl_pid" 2>/dev/null || { echo "FAIL: raw client exited early"; cat "$acl_log"; exit 1; }
    sleep 0.05
done
grep -q 'RUNG5 ACL ALL PASS' "$acl_log" || { echo "FAIL: ACL checks timed out"; cat "$acl_log"; exit 1; }

# 2) concurrency: a second client joining while the raw one still holds its
#    session must be served in full, not refused and not stalled.
second=$(QOREJS_CONNECT_TIMEOUT=3000 "$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
rc=$?
[ "$rc" -eq 0 ] || { echo "FAIL: second concurrent client failed ($rc)"; echo "$second"; exit 1; }
printf '%s' "$second" | grep -q 'RUNG5 ALL PASS' \
    || { echo "FAIL: second concurrent client did not complete"; echo "$second"; exit 1; }

# 3) the device is still healthy after both peers are gone — the state the GC
#    defect used to destroy (dead listener / wedged signal dispatch).
wait "$acl_pid"; acl_rc=$?
acl_pid=""
[ "$acl_rc" -eq 0 ] || { echo "FAIL: raw client exited $acl_rc"; cat "$acl_log"; exit 1; }

third=$("$BIN" --remote-state "127.0.0.1:$port" rung5-check.qml 2>&1)
printf '%s' "$third" | grep -q 'RUNG5 ALL PASS' \
    || { echo "FAIL: device did not accept a client after the others left"; echo "$third"; exit 1; }

echo "OK"
