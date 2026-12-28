#!/usr/bin/env bash
# requires: httpserver sql
# examples/wui/tickets: a web application with a database and users (plans/033-wui-web-app.md).
#
#   1. three tabs of two users, whose names come from the web server in front;
#   2. the tickets are in the file: a new server has them, in the first page it sends;
#   3. nobody without a name.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DIR=../../examples/wui/tickets
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d); srv_pid=""
trap '[ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }
start() {
    TICKETS_DB="$tmp/tickets.db" QOREJS_TRUSTED_PROXY=127.0.0.1 QOREJS_PROXY_USER_HEADER=X-Remote-User QOREJS_QR=0 \
        "$BIN" --serve-web $DIR/app.qml 127.0.0.1:0 --web-root $DIR/web --shared-state $DIR/tickets.qml >"$tmp/srv.log" 2>&1 &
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
page() { curl -s -H 'Accept: text/html' -H "X-Remote-User: $2" "http://127.0.0.1:$port$1" >"$tmp/page"; }
shows() { grep -q ">$1<" "$tmp/page" || { cat "$tmp/page"; die "not in the page: $1"; }; }
clean_log() { grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "the server complained"; true; }

start
timeout 40 "$BIN" wui-tickets-check.js "127.0.0.1:$port" >"$tmp/out" 2>&1
grep '^PASS' "$tmp/out" | sed 's/^/  /'
grep -q 'TICKETS OK' "$tmp/out" || { cat "$tmp/out"; die "the browsers"; }
clean_log
stop

start
page /ticket/1 ben; shows 'From tab 1'; shows 'Oil helps.'; shows 'ben'
page '/?state=all' ada; shows 'From tab 1'; shows 'closed'
[ "$(curl -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:$port/")" = 403 ] || die "a page without a name"
[ "$(curl -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:$port/tickets.css")" = 200 ] || die "no style sheet"
echo "  PASS a new server has the tickets, in the first page"
clean_log
echo "OK"
