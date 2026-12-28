#!/usr/bin/env bash
# requires: network
# What ends a screen of `qorejs --serve`: Qt.quit() and Qt.exit(), also while it starts, and
# Ctrl+C. Each ends its own session and neither the host nor the screen of somebody else.
# The same for --serve-web has test-wui-screen.sh.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmp=$(mktemp -d); srv_pid=""; other_pid=""
trap 'kill $srv_pid $other_pid 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

serve() {
    [ -n "$srv_pid" ] && { kill "$srv_pid"; wait "$srv_pid" 2>/dev/null; }
    "$BIN" --serve fixtures/wui-screen.qml tcp://127.0.0.1:0 >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 100); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && return
        kill -0 "$srv_pid" 2>/dev/null || die "server exited early"
        sleep 0.05
    done
    die "server never announced a port"
}
ends() {    # ends <keys> <what the host says>
    "$BIN" fixtures/serve-quit-client.js "$port" "$1" >"$tmp/out" 2>&1
    grep -q '^ENDED' "$tmp/out" || { cat "$tmp/out"; die "$2: the session goes on"; }
    grep -qF "session ended ($2)" "$tmp/srv.log" || die "$2: not in the log"
    echo "ok: $2"
}

serve
"$BIN" fixtures/serve-quit-client.js "$port" >"$tmp/other" 2>&1 &
other_pid=$!
for _ in $(seq 1 100); do grep -q DRAWN "$tmp/other" && break; sleep 0.05; done
ends q "Qt.quit()"
ends x "Qt.exit(3)"
ends $'\x03' "interrupted"
wait "$other_pid"; other_pid=""
grep -q '^ALIVE' "$tmp/other" || { cat "$tmp/other"; die "another client lost its screen"; }
echo "ok: another client goes on"
grep -i "warn\|ends nothing\|error" "$tmp/srv.log" && die "the host complained"

QOREJS_TEST_AT_ONCE=1 serve
ends "" "Qt.quit()"
kill -0 "$srv_pid" 2>/dev/null || die "the host is gone"
echo "OK"
