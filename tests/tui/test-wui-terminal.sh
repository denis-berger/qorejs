#!/usr/bin/env bash
# requires: httpserver
# Wui's Terminal served by --serve-web: the first page has its place, script and stylesheet
# come from the module, the example starts without a complaint. With QOREJS_WEB_SMOKE=1 also in
# a real Chrome: wui-terminal-check.js (SHOTS=<folder> for pictures). Its parts have
# ../test-wui-terminal.js.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d); srv_pid=""; chrome_pid=""
trap 'kill $srv_pid $chrome_pid 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"' EXIT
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
    chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
    [ -n "$chrome" ] || { echo "SKIP: QOREJS_WEB_SMOKE=1 but no Chrome/Chromium found"; exit 0; }
    serve fixtures/wui-terminal-page.qml
    "$chrome" --headless=new --disable-gpu --no-sandbox --hide-scrollbars --remote-debugging-port=0 \
        --remote-allow-origins='*' --user-data-dir="$tmp/chrome" about:blank >/dev/null 2>&1 &
    chrome_pid=$!
    for _ in $(seq 1 100); do [ -s "$tmp/chrome/DevToolsActivePort" ] && break; sleep 0.1; done
    ws=$(curl -s -m 10 -X PUT "http://127.0.0.1:$(head -1 "$tmp/chrome/DevToolsActivePort")/json/new?about:blank" \
         | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')
    timeout 60 "$BIN" wui-terminal-check.js "$ws" "http://127.0.0.1:$port/" "${SHOTS:-}" || die "in Chrome"
    quiet fixture
fi
echo "OK"
