#!/usr/bin/env bash
# requires: httpserver
# A Tui Screen as the document of --serve-web: wui-screen-check.js uses it as browsers do. With
# QOREJS_WEB_SMOKE=1 also in a real Chrome: wui-screen-chrome.js (SHOTS=<folder> for pictures).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

tmp=$(mktemp -d); srv_pid=""; chrome_pid=""
trap 'kill $srv_pid $chrome_pid 2>/dev/null; wait 2>/dev/null; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

serve() {   # serve <screen.qml> [options]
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
use() {     # use <part of wui-screen-check.js>
    timeout 40 "$BIN" wui-screen-check.js "$1" "127.0.0.1:$port" >"$tmp/out" 2>&1
    grep '^PASS' "$tmp/out" | sed "s/^PASS/  PASS $1:/"
    grep -q 'SCREEN OK' "$tmp/out" || { cat "$tmp/out"; die "$1"; }
    kill -0 "$srv_pid" 2>/dev/null || die "$1: the server is gone"
}
quiet() { grep -i 'error\|warn\|undefined\|⚠' "$tmp/srv.log" && die "$1: the server complained"; }
said() { grep -qF -- "$1" "$tmp/srv.log" || die "not in the log: $1"; }

# One made for --serve, as it is. It has a signal `done`.
serve ../../examples/tui/remote-dashboard.qml
use dashboard
said "ended (done)"
quiet dashboard

export QOREJS_TRUSTED_PROXY=127.0.0.1 QOREJS_PROXY_USER_HEADER=X-Remote-User
serve fixtures/wui-screen.qml
use ends
said "ended (Qt.quit())"; said "ended (Qt.exit(3))"; said "ended (Ctrl+C)"
quiet ends

serve ../../examples/wui/thermostat/Cellar.qml --shared-state ../../examples/wui/thermostat/thermostat.qml
use shared
quiet shared

QOREJS_TEST_AT_ONCE=1 serve fixtures/wui-screen.qml
use atonce
quiet atonce

serve fixtures/wui-screen-broken.qml
use broken
said "could not load fixtures/wui-screen-broken.qml: "
unset QOREJS_TRUSTED_PROXY QOREJS_PROXY_USER_HEADER

"$BIN" --serve-web fixtures/wui-screen.qml 127.0.0.1:0 --broadcast >"$tmp/srv.log" 2>&1 && die "--broadcast was accepted"
said "--broadcast is not for a terminal"
echo "  PASS --broadcast is refused"

if [ "${QOREJS_WEB_SMOKE:-}" = 1 ]; then
    chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
    [ -n "$chrome" ] || { echo "SKIP: QOREJS_WEB_SMOKE=1 but no Chrome/Chromium found"; exit 0; }
    serve fixtures/wui-screen.qml
    "$chrome" --headless=new --disable-gpu --no-sandbox --hide-scrollbars --remote-debugging-port=0 \
        --remote-allow-origins='*' --user-data-dir="$tmp/chrome" about:blank >/dev/null 2>&1 &
    chrome_pid=$!
    for _ in $(seq 1 100); do [ -s "$tmp/chrome/DevToolsActivePort" ] && break; sleep 0.1; done
    ws=$(curl -s -m 10 -X PUT "http://127.0.0.1:$(head -1 "$tmp/chrome/DevToolsActivePort")/json/new?about:blank" \
         | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')
    timeout 60 "$BIN" wui-screen-chrome.js "$ws" "http://127.0.0.1:$port/" "${SHOTS:-}" || die "in Chrome"
    quiet chrome
fi
echo "OK"
