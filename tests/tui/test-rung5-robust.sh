#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — edges found by the review (plans/030-global-review.md):
#   R1-7   `_authorize` alone (no `_acl`) is a policy: it is asked about every member;
#   R1-8   a value without a JSON form costs that value, not the peer;
#   R1-9   a call while the link is down is rejected instead of never settling;
#   R1-10  every proxy instance of a device type gets updates and signals;
#   R1-18  only declared methods can be called (`toString` is not one);
#   R1-25  a peer without the source capability learns nothing about it.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmp=$(mktemp -d); pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done; rm -rf "$tmp"; }
trap cleanup EXIT
rc=0

# serve <log> [env...]: sets $port and $pid.
serve() {
    local log="$tmp/$1.log"; shift
    env "$@" "$BIN" --serve-state fixtures/device-robust.qml 127.0.0.1:0 >"$log" 2>&1 &
    pid=$!; pids+=("$pid"); port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/^serving .* on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log")
        [ -n "$port" ] && return
        sleep 0.05
    done
    echo "FAIL: no port"; cat "$log"; exit 1
}

serve plain
out=$("$BIN" fixtures/rung5-robust.js "127.0.0.1:$port" plain 2>&1); echo "$out"
grep -q 'ROBUST ALL PASS' <<<"$out" || rc=1

serve authz QOREJS_REMOTE_TOKENS=user:user-token,admin:admin-token QOREJS_SERVE_SOURCE=/nonexistent
for role in user admin; do
    out=$("$BIN" fixtures/rung5-robust.js "127.0.0.1:$port" $role 2>&1); echo "$out"
    grep -q 'ROBUST ALL PASS' <<<"$out" || rc=1
done
[ "$(grep -c '_authorize threw' "$tmp/authz.log")" = 1 ] || { echo "FAIL a throwing hook is not reported once"; rc=1; }

serve inst
"$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-instances.qml >"$tmp/inst.out" 2>&1 &
cli=$!; pids+=("$cli")
for _ in $(seq 1 80); do grep -q '^READY' "$tmp/inst.out" && break; sleep 0.05; done
kill "$pid"
wait "$cli" || rc=1
cat "$tmp/inst.out"
grep -q 'INSTANCES ALL PASS' "$tmp/inst.out" || rc=1
grep -q 'TypeError\|cannot set' "$tmp/inst.out" && { echo "FAIL errors about a destroyed proxy"; rc=1; }

[ $rc -eq 0 ] || { echo FAIL; exit 1; }
echo "OK"
