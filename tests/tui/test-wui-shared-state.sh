#!/usr/bin/env bash
# requires: httpserver
# `--serve-web --shared-state` (plans/033-wui-web-app.md §5.2): one state document for all
# tabs, in the server's own engine, behind the module `State` (or `Device`, its older name).
#
#   1. two tabs: one instance; calls, signals, writes and answers (wui-dom-check.js);
#   2. mirrored state is in the page the server renders;
#   3. a tab that is gone is no client of the document any more;
#   4. with --broadcast, the one page is its only client;
#   5. what cannot work ends the start.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
APP=fixtures/wui-shared-app.qml
STATE=fixtures/shared/tickets.qml
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d); srv_pid=""
trap '[ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }
start() {
    QOREJS_QR=0 QOREJS_WEB_GRACE=0 "$BIN" --serve-web "$APP" 127.0.0.1:0 "$@" >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    for _ in $(seq 1 200); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && return 0
        kill -0 "$srv_pid" 2>/dev/null || die "server exited early"
        sleep 0.05
    done
    die "server never announced a port"
}
stop() { kill "$srv_pid" 2>/dev/null; wait "$srv_pid" 2>/dev/null; srv_pid=""; }
two_tabs() {
    timeout 40 "$BIN" wui-dom-check.js shared "127.0.0.1:$port" >"$tmp/out" 2>&1
    grep '^PASS' "$tmp/out" | sed 's/^/  /'
    grep -q 'SHARED OK' "$tmp/out" || { cat "$tmp/out"; die "two tabs"; }
}
clean_log() { grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "the server complained"; true; }

start --shared-state "$STATE"
two_tabs
for _ in $(seq 1 100); do grep -q '— 0 live, 0 on ' "$tmp/srv.log" && break; sleep 0.05; done
grep -q '— 1 live, 1 on ' "$tmp/srv.log" && grep -q '— 0 live, 0 on ' "$tmp/srv.log" || die "a closed tab stays a client"
curl -s -H 'Sec-Fetch-Mode: navigate' "http://127.0.0.1:$port/" >"$tmp/page"
grep -q '>count 2/2<' "$tmp/page" || die "the rendered page has no state"
clean_log
stop

start --shared-state "$STATE" --broadcast
curl -s -H 'Sec-Fetch-Mode: navigate' "http://127.0.0.1:$port/" >"$tmp/page"
grep -q '>row 1 first<' "$tmp/page" || die "--broadcast: no state in the page"
clean_log
stop

refused() {   # refused <text> <options...>
    local want="$1"; shift
    timeout 10 "$BIN" --serve-web "$APP" 127.0.0.1:0 "$@" >"$tmp/srv.log" 2>&1
    [ $? = 1 ] || die "started with $*"
    grep -q "$want" "$tmp/srv.log" || die "does not say why: $*"
}
printf 'import QtQml\nQtObject { property int x: nope( }\n' >"$tmp/Broken.qml"
refused 'could not load .*Broken.qml:2' --shared-state "$tmp/Broken.qml"
refused 'exclude each other' --shared-state "$STATE" --device "$STATE"
refused 'requires a document' --shared-state
echo "OK"
