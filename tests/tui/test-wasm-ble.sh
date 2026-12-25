#!/usr/bin/env bash
# The wasm phone-local home over the BLE link kind (plans/027-wui-local-home.md
# §8.3), page half: wui-wasm.html?app=remote&ws=ble: in headless Chrome with a
# FAKE navigator.bluetooth (fixtures/fake-web-bluetooth.js) whose GATT relays
# to a plain `--serve-state` WebSocket. Covers the page's chooser button, the
# subscribe-then-read handshake, ble-frames chunking both ways at a small MTU,
# serialized writes, the engine's BleLink and remote-state-host's ble: path;
# Device.Remote's link status (BLE · <name> · mtu N while up); a dropped
# link reaches the app as `reconnecting…`. The device half (GATT over
# BlueZ D-Bus) is tests/test-ble-seam.js.
#
# Opt-in like the other browser smokes: QOREJS_WEB_SMOKE=1, plus a wasm build
# (QOREJS_WASM_DIR, default ../../build-wasm), Chrome/Chromium and python3.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
WASM_DIR="${QOREJS_WASM_DIR:-../../build-wasm}"
DEVICE="../../examples/device/device.qml"
[ "${QOREJS_WEB_SMOKE:-}" = 1 ] || { echo "SKIP: set QOREJS_WEB_SMOKE=1 to run"; exit 0; }
[ -f "$WASM_DIR/wui-wasm.html" ] || { echo "SKIP: no wasm build in $WASM_DIR"; exit 0; }
[ -f "$WASM_DIR/ble-frames.js" ] || { echo "SKIP: wasm build predates ble-frames.js — rebuild"; exit 0; }
chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
[ -n "$chrome" ] || { echo "SKIP: no Chrome/Chromium found"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d)
web_pid=""; dev_pid=""; cpid=""; fails=0
cleanup() {
    [ -n "$cpid" ] && kill "$cpid" 2>/dev/null
    [ -n "$dev_pid" ] && kill "$dev_pid" 2>/dev/null
    [ -n "$web_pid" ] && kill "$web_pid" 2>/dev/null
    sleep 0.3; rm -rf "$tmp"
}
trap cleanup EXIT

free_port() { python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])'; }
web=$(free_port); dev=$(free_port)

# The served dir: the wasm build, plus a copy of the page that loads the fake
# right after ble-frames.js (localhost is a secure context, as Web Bluetooth
# requires — the fake replaces the API, not the rule).
site="$tmp/site"; mkdir -p "$site"
for f in "$WASM_DIR"/*; do ln -s "$(cd "$(dirname "$f")" && pwd)/$(basename "$f")" "$site/"; done
rm "$site/wui-wasm.html"
cp fixtures/fake-web-bluetooth.js "$site/"
sed "s|<script src=\"ble-frames.js\"></script>|&\n  <script>window.__fakeBle = { ws: \"ws://127.0.0.1:$dev/device\", mtu: 23 };</script>\n  <script src=\"fake-web-bluetooth.js\"></script>|" \
    "$WASM_DIR/wui-wasm.html" >"$site/wui-wasm.html"
grep -q fake-web-bluetooth "$site/wui-wasm.html" || { echo "FAIL: could not inject the fake"; exit 1; }

python3 -m http.server "$web" --bind 127.0.0.1 --directory "$site" >"$tmp/web.log" 2>&1 &
web_pid=$!
QOREJS_ALLOW_ORIGIN="http://localhost:$web" "$BIN" --serve-state "$DEVICE" "127.0.0.1:$dev" >"$tmp/dev.log" 2>&1 &
dev_pid=$!
for _ in $(seq 1 50); do grep -q "127.0.0.1:$dev" "$tmp/dev.log" && break; sleep 0.1; done
for _ in $(seq 1 50); do curl -s -o /dev/null "http://127.0.0.1:$web/" && break; sleep 0.1; done

prof="$tmp/prof"; mkdir -p "$prof"
"$chrome" --headless=new --disable-gpu --no-sandbox --remote-debugging-port=0 \
    --remote-allow-origins='*' --user-data-dir="$prof" about:blank >/dev/null 2>&1 &
cpid=$!
for _ in $(seq 1 100); do [ -s "$prof/DevToolsActivePort" ] && break; sleep 0.1; done
dport=$(head -1 "$prof/DevToolsActivePort" 2>/dev/null)
wsu=$(curl -s -X PUT "http://127.0.0.1:$dport/json/new?about:blank" \
      | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')

# One page run, a small state machine in the until-js: tap the chooser button,
# wait for the live app, toggle the LED (a call round trip), drop the link.
txt="document.body.innerText"
UNTIL="(function () {
    var s = window.__smoke = window.__smoke || { step: 0 };
    var b = document.getElementById('qore-ble-go');
    if (s.step === 0) {
        if (b && !b.hidden && $txt.indexOf('over Bluetooth') >= 0) { s.step = 1; b.click(); }
        return false;
    }
    if (s.step === 1) {
        if ($txt.indexOf('link: connected') >= 0 && $txt.indexOf('cpu: ') >= 0 &&
            $txt.indexOf('BLE · ') >= 0 && $txt.indexOf('mtu 23') >= 0) {
            s.step = 2; s.online = true;
            document.querySelector('[data-k=toggle]').click();
        }
        return false;
    }
    if (s.step === 2) {
        if ($txt.indexOf('toggleLed() -> true') >= 0 && $txt.indexOf('led: ON') >= 0) {
            s.step = 3; s.called = true; window.__fakeBle.drop();
        }
        return false;
    }
    if (s.step === 3) return $txt.indexOf('link: reconnecting') >= 0;
    return false;
})()"
timeout 90 "$BIN" chrome-cdp.js "$wsu" "http://localhost:$web/wui-wasm.html?app=remote&ws=ble:" \
    800x600 - "$UNTIL" 60000 >"$tmp/cdp.out" 2>&1
rc=$?
stats=$("$BIN" cdp-eval.js "$wsu" "JSON.stringify({ s: window.__smoke, f: { chosen: window.__fakeBle.chosen, writes: window.__fakeBle.writes, maxChunk: window.__fakeBle.maxChunk, overlap: window.__fakeBle.overlap } })" 2>/dev/null | sed -n 's/^CDP VALUE //p' \
        | python3 -c 'import json,sys; v=json.loads(sys.stdin.read() or "null"); print(v if isinstance(v,str) else json.dumps(v))')

check() {   # <cond 0/1> <name>
    if [ "$1" = 1 ]; then echo "ok: $2"; else echo "FAIL: $2"; fails=$((fails + 1)); fi
}
has() { grep -q "$1" <<<"$stats" && echo 1 || echo 0; }
check $([ $rc = 0 ] && echo 1 || echo 0) "chooser tap -> live app (BLE · mtu 23) -> call -> dropped link shows reconnecting"
if [ $rc != 0 ]; then
    grep "^CDP" "$tmp/cdp.out" | grep -v 'DOM' | head -5
    grep "^CONSOLE" "$tmp/cdp.out" | tail -10
    grep -v cpuTemperature "$tmp/dev.log" | tail -10
fi
echo "stats: $stats"
check "$(has '"chosen":true')" "the chooser filter named the seam service"
check "$(has '"overlap":0')" "writes never overlapped (one GATT op in flight)"
check "$(python3 -c 'import json,sys; d=(json.loads(sys.argv[1] or "{}") or {}).get("f",{}); print(1 if d.get("writes",0)>2 and 0<d.get("maxChunk",0)<=20 else 0)' "$stats")" \
    "frames chunked to mtu - 3 (23 - 3) on the way up"
grep -q "peer.*connected from" "$tmp/dev.log"; check $([ $? = 0 ] && echo 1 || echo 0) "the device saw the peer"

[ $fails = 0 ] && echo "PASS" || { echo "$fails failure(s)"; exit 1; }
