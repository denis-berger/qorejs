#!/usr/bin/env bash
# WUI rung 0 — a browser on the EXISTING state seam (plans/wui.md §11.1).
#
#   1. the device host answers HTTP: `/` (auto page by default), `/_auto/`,
#      `/_qore/device-client.js`, all out of qrc;
#   2. where `/` comes from: --web-root beats the document's `_webRoot`, which
#      beats the auto page — and a NAMED root that is missing or has no
#      index.html fails startup instead of falling through;
#   3. the foreign-origin refusal every host now installs (cross-site WebSocket
#      hijacking), and the allow-list still layered on it;
#   4. the client library itself, run in qorejs through a browser-WebSocket shim
#      (wui-client-check.js): API round-trips, resume across a device restart on
#      the same interface, stop on a changed one, stop on an identity refusal;
#   5. QOREJS_WEB_SMOKE=1: the auto page in a real headless Chrome, if present.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d)
srv_pid=""; cli_pid=""
cleanup() {
    [ -n "$cli_pid" ] && kill "$cli_pid" 2>/dev/null
    [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT

die() { echo "FAIL: $*"; [ -f "$tmp/srv.log" ] && sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

# start_server <args...> — the host on 127.0.0.1:<port>; sets $port.
start_server() {
    : >"$tmp/srv.log"
    "$BIN" --serve-state "$@" >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 100); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
        [ -n "$port" ] && return 0
        kill -0 "$srv_pid" 2>/dev/null || die "server exited early"
        sleep 0.05
    done
    die "server never announced a port"
}
stop_server() { kill "$srv_pid" 2>/dev/null; wait "$srv_pid" 2>/dev/null; srv_pid=""; }

# get <path> — sets $code/$ctype, body in $tmp/body.
get() {
    local out
    out=$(curl -s --path-as-is -o "$tmp/body" -w '%{http_code} %{content_type}' "http://127.0.0.1:$port$1")
    code=${out%% *}; ctype=${out#* }
}

# wait_for <file> <marker> <pid> — until the marker shows, the pid dies, or 15 s.
wait_for() {
    for _ in $(seq 1 300); do
        grep -q "$2" "$1" && return 0
        grep -q '^FAIL' "$1" && { cat "$1"; die "client: $(grep '^FAIL' "$1")"; }
        kill -0 "$3" 2>/dev/null || { cat "$1"; die "client exited before '$2'"; }
        sleep 0.05
    done
    cat "$1"; die "timed out waiting for '$2'"
}

origin_check() {   # <origin> <ACCEPTED|REFUSED>
    local out
    out=$("$BIN" wui-client-check.js origin "127.0.0.1:$port" "$1" 2>&1)
    printf '%s' "$out" | grep -q "ORIGIN $2" || { echo "$out"; die "origin $1: expected $2"; }
}

# --- 1. HTTP surface, zero config ---------------------------------------------
start_server "$DEVICE" 127.0.0.1:0
grep -q '^web: http://127.0.0.1:[0-9]*/ (auto page' "$tmp/srv.log" || die "no auto-page web line"

get /
[ "$code" = 200 ] && [[ "$ctype" == text/html* ]] || die "/ -> $code $ctype"
grep -q '/_qore/device-client.js' "$tmp/body" || die "/ is not the auto page"
get /_auto/
[ "$code" = 200 ] && grep -q '/_qore/device-client.js' "$tmp/body" || die "/_auto/ -> $code"
get /_auto
[ "$code" = 301 ] || die "/_auto (no slash) -> $code, want a redirect"
get /_qore/device-client.js
[ "$code" = 200 ] && [[ "$ctype" == *javascript* ]] || die "client lib -> $code $ctype"
grep -q 'DeviceClient' "$tmp/body" || die "client lib body"
get /_qore/../../serve-state-host.js
[ "$code" != 200 ] || die "path traversal out of the web assets served a host script"
echo "ok: auto page, /_auto/, client library served from qrc"

# --- 3. origin gate -------------------------------------------------------------
origin_check "http://127.0.0.1:$port" ACCEPTED
origin_check "http://evil.example" REFUSED
grep -q 'refused upgrade: foreign origin http://evil.example' "$tmp/srv.log" \
    || die "foreign origin refusal not logged"
# A NAME is not self-evidently this device: DNS rebinding forges a matching
# Host for a name, never for an IP literal.
origin_check "http://localhost.example:$port" REFUSED
echo "ok: zero-config host accepts its own page, refuses a foreign origin"

# --- 4. the client library, live ------------------------------------------------
"$BIN" wui-client-check.js live "127.0.0.1:$port" >"$tmp/cli.log" 2>&1 &
cli_pid=$!
wait_for "$tmp/cli.log" 'PHASE1 OK' "$cli_pid"
echo "ok: client API (set/call/stream/read-only/undeclared)"

stop_server
start_server "$DEVICE" "127.0.0.1:$port"
wait_for "$tmp/cli.log" 'RESUMED OK' "$cli_pid"
echo "ok: same interface after a device restart -> resumed"

stop_server
start_server fixtures/device-v2.qml "127.0.0.1:$port"
wait_for "$tmp/cli.log" 'CHANGED OK' "$cli_pid"
wait "$cli_pid"; rc=$?; cli_pid=""
[ "$rc" -eq 0 ] || { cat "$tmp/cli.log"; die "live client exited $rc"; }
echo "ok: changed interface -> client stops"
stop_server

# --- 2. where `/` comes from ----------------------------------------------------
start_server fixtures/wui-device.qml 127.0.0.1:0
grep -q '^web: .*(_webRoot ' "$tmp/srv.log" || die "web line does not name _webRoot"
get /
grep -q 'WUI-DOC-ROOT' "$tmp/body" || die "_webRoot page not served at /"
get /_auto/
grep -q '/_qore/device-client.js' "$tmp/body" || die "/_auto/ lost beside a custom root"
stop_server
echo "ok: document _webRoot serves /, auto page stays at /_auto/"

mkdir -p "$tmp/flagroot" "$tmp/noindex"
echo 'FLAG-ROOT' >"$tmp/flagroot/index.html"
start_server fixtures/wui-device.qml 127.0.0.1:0 --web-root "$tmp/flagroot"
get /
grep -q 'FLAG-ROOT' "$tmp/body" || die "--web-root did not beat _webRoot"
stop_server
echo "ok: --web-root beats _webRoot"

must_fail() {   # <expected message> <args...>
    local want="$1"; shift
    local out rc
    out=$(timeout 10 "$BIN" --serve-state "$@" 2>&1); rc=$?
    [ "$rc" -ne 0 ] || { echo "$out"; die "started with a bad web root ($*)"; }
    printf '%s' "$out" | grep -q "$want" || { echo "$out"; die "no '$want' for ($*)"; }
    printf '%s' "$out" | grep -q '^serving ' && { echo "$out"; die "printed the readiness line"; }
    return 0
}
must_fail 'is not a directory' "$DEVICE" 127.0.0.1:0 --web-root "$tmp/nonexistent"
must_fail 'has no index.html' "$DEVICE" 127.0.0.1:0 --web-root "$tmp/noindex"
must_fail '(_webRoot) is not a directory' fixtures/wui-device-missing.qml 127.0.0.1:0
must_fail 'requires a directory' "$DEVICE" 127.0.0.1:0 --web-root
echo "ok: a named root that is missing or has no index.html fails startup"

# --- 3b. allow-list on top of the own-page rule ---------------------------------
QOREJS_ALLOW_ORIGIN="http://cm4.local:4242" start_server "$DEVICE" 127.0.0.1:0
origin_check "http://127.0.0.1:$port" ACCEPTED
origin_check "http://cm4.local:4242" ACCEPTED
origin_check "http://evil.example" REFUSED
stop_server
echo "ok: allow-list admits a named origin; own page and refusal unchanged"

# --- 4b. identity refusal stops the client --------------------------------------
QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" 127.0.0.1:0
out=$("$BIN" wui-client-check.js anon "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'UNAUTHORIZED OK' || { echo "$out"; die "anonymous browser client"; }
stop_server
echo "ok: an authz host's refusal stops the client (no reconnect loop)"

# --- 5. real browser, opt-in ----------------------------------------------------
if [ "${QOREJS_WEB_SMOKE:-}" = 1 ]; then
    chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
    if [ -z "$chrome" ]; then
        echo "SKIP: QOREJS_WEB_SMOKE=1 but no Chrome/Chromium found"
    else
        start_server "$DEVICE" 127.0.0.1:0
        timeout 60 "$chrome" --headless=new --disable-gpu --no-sandbox \
            --user-data-dir="$tmp/chrome" --virtual-time-budget=3000 \
            --dump-dom "http://127.0.0.1:$port/" >"$tmp/dom.html" 2>/dev/null
        grep -q 'class="pill open">open<' "$tmp/dom.html" || die "browser never reached open"
        for p in systemDescription cpuTemperature model ledOn; do
            grep -q "<td class=\"name\">$p<" "$tmp/dom.html" || die "browser page lacks $p"
        done
        grep -q '<output aria-label="model">CM4</output>' "$tmp/dom.html" || die "model value not rendered"
        stop_server
        echo "ok: auto page renders live in headless Chrome"
    fi
fi

echo "OK"
