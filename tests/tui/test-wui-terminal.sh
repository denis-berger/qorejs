#!/usr/bin/env bash
# requires: httpserver
# Wui's Terminal served by --serve-web: the first page has its place, script and stylesheet
# come from the module, the example starts without a complaint. With QOREJS_WEB_SMOKE=1 also in
# a real Chrome: wui-terminal-check.js (SHOTS=<folder> for pictures). Its parts have
# ../test-wui-terminal.js.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
. ./browser.sh
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d); srv_pid=""
trap 'kill $srv_pid 2>/dev/null; close_browser; wait 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

serve() {   # serve <app.qml> [options]
    [ -n "$srv_pid" ] && { kill "$srv_pid"; wait "$srv_pid" 2>/dev/null; }
    QOREJS_QR=0 "$BIN" --serve-web "$1" 127.0.0.1:0 "${@:2}" >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 200); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || die "$1: server exited early"
        sleep 0.05
    done
    [ -n "$port" ] || die "$1: server never announced a port"
}
get() { curl -s -m 10 -H "Accept: text/html" -H "Sec-Fetch-Mode: navigate" -H "Sec-Fetch-Dest: document" "http://127.0.0.1:$port$1"; }
quiet() { grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "$1: the server complained"; }

example=../../examples/wui/terminal
serve "$example/app.qml" --web-root "$example/web"
get / >"$tmp/page.html"
[ "$(grep -o '<qore-terminal [^>]*tabindex="-1"[^>]*></qore-terminal>' "$tmp/page.html" | wc -l)" = 2 ] || die "no place for the terminals in the first page"
grep -q 'aria-label="Processes"' "$tmp/page.html" || die "aria-label"
grep -q '<link[^>]*_qore/mod/Wui/terminal.css' "$tmp/page.html" || die "stylesheet not in the first page"
get /_qore/mod/Wui/terminal.js | cmp -s - ../../lib/wui/web/terminal.js || die "terminal.js"
get /_qore/mod/Wui/terminal.css | cmp -s - ../../lib/wui/web/terminal.css || die "terminal.css"
quiet example
echo "ok: the example is served"

if [ "${QOREJS_WEB_SMOKE:-}" = 1 ]; then
    [ -n "$(browser_command)" ] || { echo "SKIP: QOREJS_WEB_SMOKE=1 but no browser found"; exit 0; }
    serve fixtures/wui-terminal-page.qml
    open_browser --hide-scrollbars || exit 1
    timeout 60 "$BIN" wui-terminal-check.js "$page" "http://127.0.0.1:$port/" "${SHOTS:-}" || die "in ${QOREJS_BROWSER:-Chrome}"
    quiet fixture
fi
echo "OK"
