#!/usr/bin/env bash
# requires: httpserver
# `--serve-web --shared-state` (plans/033-wui-web-app.md §5.2): one state document for all
# tabs, in the server's own engine, behind the module `State` (or `Device`, its older name).
#
#   1. two tabs: one instance; calls, signals, writes and answers (wui-dom-check.js);
#   2. mirrored state is in the page the server renders;
#   3. a tab that is gone is no client of the document any more;
#   4. with --broadcast, the one page is its only client;
#   5. a page waits for the calls its document makes (§5.3), and not for ever;
#   6. what a tab will not have is said at the start;
#   7. what cannot work ends the start.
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
browser() {   # browser <mode of wui-dom-check.js> <its last line>
    timeout 40 "$BIN" wui-dom-check.js "$1" "127.0.0.1:$port" >"$tmp/out" 2>&1
    grep '^PASS' "$tmp/out" | sed 's/^/  /'
    grep -q "$2" "$tmp/out" || { cat "$tmp/out"; die "browser: $1"; }
}
page() {      # page <path>: into $tmp/page, and how long it took into $ms
    ms=$(curl -s -H 'Sec-Fetch-Mode: navigate' -H 'Accept: text/html' -o "$tmp/page" -w '%{time_total}' "http://127.0.0.1:$port$1" |
         awk '{ printf "%d", $1 * 1000 }')
}
shows() { grep -q ">$1<" "$tmp/page" || { cat "$tmp/page"; die "not in the page: $1"; }; }
clean_log() { grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "the server complained"; true; }

start --shared-state "$STATE"
browser shared 'SHARED OK'
for _ in $(seq 1 100); do grep -q '— 0 live, 0 on ' "$tmp/srv.log" && break; sleep 0.05; done
grep -q '— 1 live, 1 on ' "$tmp/srv.log" && grep -q '— 0 live, 0 on ' "$tmp/srv.log" || die "a closed tab stays a client"
page /
shows 'count 2/2'
shows 'row 2 second'
clean_log
stop

start --shared-state "$STATE" --broadcast
page /
shows 'row 1 first'
clean_log
stop

APP=fixtures/wui-first-paint.qml
start --shared-state "$STATE"
page /ticket/1; shows 'ticket first'
page /chain;    shows 'chain 4'
page /moved;    shows 'ticket first'
page /never;    shows 'never, but first'
[ "$ms" -ge 190 ] || die "did not wait for the answer: $ms ms"
[ "$ms" -lt 5000 ] || die "waited $ms ms for an answer that never comes"
stop
# Four pages may wait for their browsers at a time, so a new server.
start --shared-state "$STATE"
browser first 'FIRST OK'
# Without calls there is nothing to wait for. The best of three: the computer may be busy.
best=9999
for _ in 1 2 3; do page /none; shows 'nothing asked'; [ "$ms" -lt "$best" ] && best=$ms; done
[ "$best" -lt 190 ] || die "a page without calls waited: $best ms"
echo "  a page: $best ms without a call"
clean_log
stop

printf 'import QtQml\nQtObject { property int n: 1; property var rows: []; property var _own: []; property var word: "x" }\n' >"$tmp/tickets.qml"
APP=fixtures/wui-first-paint.qml
start --shared-state "$tmp/tickets.qml"
grep -q '⚠ .*tickets.qml: tabs do not have these, .*: rows\. A method' "$tmp/srv.log" || die "says nothing about a list"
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
