#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — a device that goes silent (lost power, left the network).
#
# Nothing is closed then, and TCP notices after minutes; the client asks
# ({t:"ping"}) and gives the link up by itself. A frozen process (SIGSTOP) looks
# just like that from outside: its sockets stay open and take data.
#   1. frozen: `Remote` goes down with "no answer from the device" within seconds
#   2. thawed: the redial connects again
#   3. a device that is only quiet (nothing to say) is NOT given up
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
tmp=$(mktemp -d)
dev="" cli=""
cleanup() {
    [ -n "$dev" ] && { kill -CONT "$dev"; kill "$dev"; } 2>/dev/null
    [ -n "$cli" ] && kill "$cli" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT
die() { echo "FAIL: $*"; cat "$tmp"/*.log; exit 1; }
serve() {
    "$BIN" --serve-state "$1" 127.0.0.1:0 >"$tmp/dev.log" 2>&1 &
    dev=$!
    port=""
    for _ in $(seq 1 100); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/dev.log" | head -1)
        [ -n "$port" ] && return 0
        sleep 0.05
    done
    die "server never announced a port"
}
await() { for _ in $(seq 1 "$2"); do grep -q "$1" "$tmp/cli.log" && return 0; sleep 0.1; done; return 1; }

serve ../../examples/device/device.qml
"$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-silent.qml 2>"$tmp/cli.log" >/dev/null &
cli=$!
await SILENT_ARMED 80 || die "the client never came up"
kill -STOP "$dev"
await SILENT_DOWN 60 || die "a frozen device was not noticed"
grep -q "SILENT_DOWN reconnecting (no answer from the device)" "$tmp/cli.log" || die "wrong reason"
kill -CONT "$dev"
wait "$cli"; rc=$?; cli=""
[ "$rc" = 0 ] && grep -q SILENT_BACK "$tmp/cli.log" || die "did not come back"
kill "$dev"; wait "$dev" 2>/dev/null; dev=""
echo "ok: a frozen device is given up, and dialled again"

serve fixtures/auto-args.qml
"$BIN" --remote-state "127.0.0.1:$port" fixtures/rung5-quiet.qml 2>"$tmp/cli.log" >/dev/null || die "a quiet device was given up"
echo "ok: a quiet device is kept"
echo "OK"
