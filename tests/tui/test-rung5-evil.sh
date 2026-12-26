#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — a hostile device (review finding R1-3,
# plans/030-global-review.md). The client turns the device's interface frame
# into QML source, a file name and lookup keys, so all of it is untrusted: a
# device, or whoever answers in its place, must not run code, write files
# outside the module directory or reach Object.prototype on the client.
#   refused whole, with a reason: code as the object id, a path or the relay's
#     own name as the type name, a malformed member list; not cached either;
#   harmless: a line separator in the type name comment, an inherited
#     Object.prototype name as a member type or as an object id.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

root=$(mktemp -d); pid=""
cleanup() { [ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -rf "$root"; }
trap cleanup EXIT
bad=0
fail() { echo "FAIL $*"; bad=1; }

# run <variant>: client output in $out, exit code in $rc; $dir is its own.
run() {
    dir="$root/$1"; mkdir -p "$dir/tmp/deep" "$dir/cache"
    "$BIN" fixtures/rung5-evil-server.js "$1" >"$dir/srv.log" 2>&1 &
    pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/^serving evil on 127\.0\.0\.1:\([0-9]\+\)$/\1/p' "$dir/srv.log")
        [ -n "$port" ] && break
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: no evil server"; cat "$dir/srv.log"; exit 1; }
    out=$(TMPDIR="$dir/tmp/deep" EVIL_MARK="$dir/ran" QOREJS_DEVICE_CACHE="$dir/cache" \
          timeout 10 "$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-evil.qml 2>&1); rc=$?
    kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; pid=""
    [ -e "$dir/ran" ] && fail "$1: the device ran code on the client"
    # Anything but the module's own temp directory is an escape.
    local stray
    stray=$(find "$dir/tmp" -mindepth 1 -maxdepth 2 ! -path "$dir/tmp/deep" ! -name 'qorejs-*')
    [ -z "$stray" ] || fail "$1: wrote outside the module directory: $stray"
}

run good
[[ $rc -eq 0 && "$out" == *"app: temp=5 polluted=undefined"* ]] || fail "good: rc $rc: $out"
[ -n "$(ls "$dir/cache")" ] || fail "good: the interface was not cached"

for v in id name relay shape; do
    run "$v"
    [[ $rc -eq 1 && "$out" == *"unusable interface"* ]] || fail "$v: not refused (rc $rc): $out"
    [ -z "$(ls "$dir/cache")" ] || fail "$v: a refused interface was cached"
done
for v in comment type proto; do
    run "$v"
    [[ $rc -eq 0 && "$out" == *"app: temp=5 polluted=undefined"* ]] || fail "$v: rc $rc: $out"
done

# A cache written before the check existed (or tampered with) must not be used:
# the client would fail on every start, also with a good device.
run good
printf '{"t":"iface","id":"0)","name":"Dev","iface":{"properties":[]}}' >"$dir/bad.json"
"$BIN" fixtures/rung5-evil-server.js good >"$dir/srv.log" 2>&1 & pid=$!
for _ in $(seq 1 60); do port=$(sed -n 's/^serving evil on 127\.0\.0\.1:\([0-9]\+\)$/\1/p' "$dir/srv.log"); [ -n "$port" ] && break; sleep 0.05; done
mkdir -p "$dir/cache2"; cp "$dir/bad.json" "$dir/cache2/127.0.0.1_$port.json"
out=$(QOREJS_DEVICE_CACHE="$dir/cache2" timeout 10 "$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-evil.qml 2>&1); rc=$?
[[ $rc -eq 0 && "$out" == *"app: temp=5"* && "$out" == *"ignoring unreadable interface cache"* ]] \
    || fail "bad cache: rc $rc: $out"

[ $bad -eq 0 ] || exit 1
echo "OK"
