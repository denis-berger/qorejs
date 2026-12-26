#!/usr/bin/env bash
# requires: httpserver
# WUI rung 0 — a browser on the EXISTING state seam (plans/020-wui.md §11.1).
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
#   5. browser login (slice 2): /_qore/login trades a token for an HttpOnly
#      session cookie, the upgrade gate accepts that cookie (beside an
#      acceptable Origin only), the authz host takes the principal from it, and
#      the cookie dies with a rotated token or a restart without QOREJS_WEB_SECRET;
#   6. QOREJS_WEB_SMOKE=1: the auto page in a real headless Chrome, if present.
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
    "$BIN" "${SERVE_MODE:---serve-state}" "$@" >"$tmp/srv.log" 2>&1 &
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

origin_check() {   # <origin> <ACCEPTED|REFUSED> [cookie]
    local out
    out=$("$BIN" wui-client-check.js origin "127.0.0.1:$port" "$1" "${3:-}" 2>&1)
    printf '%s' "$out" | grep -q "ORIGIN $2" || { echo "$out"; die "origin $1 ${3:+(cookie)}: expected $2"; }
}

# post <path> <body> [origin] — POST with the cookie jar; sets $code/$ctype.
post() {
    local out
    out=$(curl -s -o "$tmp/body" -D "$tmp/hdrs" -c "$tmp/jar" -X POST \
          ${3:+-H "Origin: $3"} -H 'Content-Type: application/json' --data "$2" \
          -w '%{http_code} %{content_type}' "http://127.0.0.1:$port$1")
    code=${out%% *}; ctype=${out#* }
}
# The session cookie the last successful login set, as a Cookie header value.
jar_cookie() { awk '$6 ~ /^qore_session_/ { print $6 "=" $7 }' "$tmp/jar" | tail -1; }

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
get /_qore/session
[ "$code" = 200 ] && grep -q '"auth":"none"' "$tmp/body" || die "zero-config session -> $code $(cat "$tmp/body")"
post /_qore/login '{"token":"x"}'
[ "$code" = 404 ] || die "zero-config login -> $code, want 404"
echo "ok: zero-config host: no session needed, nothing to log in to"

# --- 3. origin gate -------------------------------------------------------------
origin_check "http://127.0.0.1:$port" ACCEPTED
origin_check "http://evil.example" REFUSED
grep -q 'refused upgrade: foreign origin http://evil.example' "$tmp/srv.log" \
    || die "foreign origin refusal not logged"
# A NAME is not self-evidently this device: DNS rebinding forges a matching
# Host for a name, never for an IP literal.
origin_check "http://localhost.example:$port" REFUSED
echo "ok: zero-config host accepts its own page, refuses a foreign origin"
# The device's own mDNS name is the exception: `.local` never resolves from
# public DNS, so no rebinding page can own it. The browser sends the name it
# was given as Host; curl stands in for it (a raw upgrade, status only).
own_mdns="$(hostname | cut -d. -f1 | tr '[:upper:]' '[:lower:]').local"
[ "$own_mdns" != ".local" ] || die "no hostname to test the own-name rule with"
upgrade_code() {   # <host header> <origin> — prints the upgrade's HTTP status
    curl -s -o /dev/null -m 2 -w '%{http_code}' \
         -H "Host: $1" -H "Origin: $2" -H 'Connection: Upgrade' -H 'Upgrade: websocket' \
         -H 'Sec-WebSocket-Version: 13' -H 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==' \
         "http://127.0.0.1:$port/device"
}
c=$(upgrade_code "$own_mdns:$port" "http://$own_mdns:$port")
[ "$c" = 101 ] || die "own mDNS name $own_mdns refused ($c)"
c=$(upgrade_code "${own_mdns^^}:$port" "http://${own_mdns^^}:$port")
[ "$c" = 101 ] || die "own mDNS name, upper case, refused ($c)"
c=$(upgrade_code "x$own_mdns:$port" "http://x$own_mdns:$port")
[ "$c" = 403 ] || die "another .local name accepted ($c)"
c=$(upgrade_code "${own_mdns%.local}.example:$port" "http://${own_mdns%.local}.example:$port")
[ "$c" = 403 ] || die "own short name under another domain accepted ($c)"
c=$(upgrade_code "127.0.0.1:$port" "http://$own_mdns:$port")
[ "$c" = 403 ] || die "own mDNS origin with a mismatched Host accepted ($c)"
echo "ok: the device's own <hostname>.local counts as its own page"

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

# --- 5. browser login ------------------------------------------------------------
export QOREJS_WEB_SECRET="k-one"
QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" 127.0.0.1:0
grep -q 'browser login required' "$tmp/srv.log" || die "web line does not say login is required"
grep -q 'browser login over plain http' "$tmp/srv.log" || die "no plain-http login warning"
own="http://127.0.0.1:$port"
get /_qore/session
[ "$code" = 401 ] || die "session without a cookie -> $code"
post /_qore/login '{"token":"nope"}' "$own"
[ "$code" = 401 ] || die "wrong token -> $code"
post /_qore/login '{"token":"s3cr3t"}' "http://evil.example"
[ "$code" = 403 ] || die "login from a foreign origin -> $code"
post /_qore/login '{"token":"s3cr3t"}' "$own"
[ "$code" = 200 ] && [[ "$ctype" == application/json* ]] || die "login -> $code $ctype"
grep -q '"principal":"ops"' "$tmp/body" || die "login body $(cat "$tmp/body")"
sc=$(grep -i '^set-cookie:' "$tmp/hdrs" | tr -d '\r')
for attr in "qore_session_$port=" HttpOnly SameSite=Strict Path=/ Max-Age=43200; do
    [[ "$sc" == *"$attr"* ]] || die "Set-Cookie lacks $attr: $sc"
done
[[ "$sc" != *Secure* ]] || die "Secure cookie over plain http: $sc"
cookie=$(jar_cookie)
[ -n "$cookie" ] || die "no cookie in the jar"
curl -s -o "$tmp/body" -b "$tmp/jar" "http://127.0.0.1:$port/_qore/session"
grep -q '"auth":"session","principal":"ops"' "$tmp/body" || die "session with cookie: $(cat "$tmp/body")"
echo "ok: login route: wrong token 401, foreign origin 403, cookie HttpOnly+SameSite=Strict"

origin_check "$own" ACCEPTED "$cookie"
origin_check "$own" REFUSED
origin_check "http://evil.example" REFUSED "$cookie"
last=${cookie: -1}; [ "$last" = 0 ] && flip=1 || flip=0
origin_check "$own" REFUSED "${cookie%?}$flip"         # tampered MAC
origin_check "$own" REFUSED "${cookie/ops/ro}"         # forged principal
grep -q 'browser with no valid session' "$tmp/srv.log" || die "cookie-less browser refusal not logged"
echo "ok: upgrade gate: cookie + own origin only; forged/tampered refused"


"$BIN" wui-client-check.js login "127.0.0.1:$port" s3cr3t "$cookie" >"$tmp/cli.log" 2>&1 &
cli_pid=$!
wait_for "$tmp/cli.log" 'LOGIN OK' "$cli_pid"
wait "$cli_pid"; cli_pid=""
grep -q 'auth as ops (role ops) via session cookie' "$tmp/srv.log" || die "principal not taken from the cookie"
echo "ok: client: refused -> probe -> unauthorized, login -> connected as ops, logout"

# Lifetime of a session across restarts (same port: the cookie name has it).
stop_server
QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" "127.0.0.1:$port"
origin_check "$own" ACCEPTED "$cookie"
stop_server
QOREJS_REMOTE_TOKENS="ops:r0tated" start_server "$DEVICE" "127.0.0.1:$port"
origin_check "$own" REFUSED "$cookie"
stop_server
QOREJS_WEB_SECRET="" QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" "127.0.0.1:$port"
origin_check "$own" REFUSED "$cookie"
stop_server
echo "ok: QOREJS_WEB_SECRET keeps sessions across a restart; a rotated token or a random key kills them"

# The legacy single token: login trades it for an "@" session; the qorejs
# Bearer path is unchanged (test-remote-auth.sh).
QOREJS_REMOTE_TOKEN="t0k" start_server "$DEVICE" 127.0.0.1:0
own="http://127.0.0.1:$port"
origin_check "$own" REFUSED
post /_qore/login '{"token":"t0k"}' "$own"
[ "$code" = 200 ] || die "legacy-token login -> $code"
origin_check "$own" ACCEPTED "$(jar_cookie)"
stop_server
unset QOREJS_WEB_SECRET
echo "ok: legacy QOREJS_REMOTE_TOKEN host: browser gets in by login"

# A browser that HAS a token (the wasm client, wui-local-home §6): from an
# explicitly allow-listed foreign Origin it may skip the cookie and identify by
# hello. The own page keeps refuse-then-login; an unlisted origin stays out.
hello_check() {   # <origin> <token> <ACCEPTED|UNAUTHORIZED|REFUSED> [ws path]
    local out
    out=$("$BIN" wui-client-check.js hello "127.0.0.1:$port" "$1" "$2" ${4:-} 2>&1)
    printf '%s' "$out" | grep -q "HELLO $3" || { echo "$out"; die "hello from $1: expected $3"; }
}
QOREJS_ALLOW_ORIGIN="http://app.example" QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" 127.0.0.1:0
hello_check "http://app.example" s3cr3t ACCEPTED
hello_check "http://app.example" nope UNAUTHORIZED
hello_check "http://evil.example" s3cr3t REFUSED
hello_check "http://127.0.0.1:$port" s3cr3t REFUSED
grep -q 'auth as ops (role ops) via hello' "$tmp/srv.log" || die "principal not taken from the hello"
stop_server
# Only the state seam has hello: --serve-web must not open the same door.
QOREJS_ALLOW_ORIGIN="http://app.example" QOREJS_REMOTE_TOKENS="ops:s3cr3t" \
    SERVE_MODE=--serve-web start_server ../../examples/wui/todo.qml 127.0.0.1:0
hello_check "http://app.example" s3cr3t REFUSED /wui
grep -q 'browser with no valid session (http://app.example)' "$tmp/srv.log" \
    || die "--serve-web did not refuse the cookie-less browser at the gate"
stop_server
echo "ok: allow-listed foreign browser identifies by hello; own page, unlisted origin and --serve-web refused"

if command -v openssl >/dev/null 2>&1 &&
   openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
        -days 1 -subj /CN=127.0.0.1 >/dev/null 2>&1; then
    QOREJS_TLS_CERT="$tmp/cert.pem" QOREJS_TLS_KEY="$tmp/key.pem" QOREJS_REMOTE_TOKEN="t0k" \
        start_server "$DEVICE" 127.0.0.1:0
    sc=$(curl -sk -o /dev/null -D - -X POST -H 'Content-Type: application/json' \
         --data '{"token":"t0k"}' "https://127.0.0.1:$port/_qore/login" | grep -i '^set-cookie:')
    [[ "$sc" == *"; Secure"* ]] || die "no Secure attribute under TLS: $sc"
    stop_server
    echo "ok: Secure cookie under TLS"
fi

# --- 6. real browser, opt-in ----------------------------------------------------
# Driven over the DevTools protocol in real time (chrome-cdp.sh / chrome-cdp.js).
. ./chrome-cdp.sh
if [ "${QOREJS_WEB_SMOKE:-}" = 1 ]; then
    chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
    if [ -z "$chrome" ]; then
        echo "SKIP: QOREJS_WEB_SMOKE=1 but no Chrome/Chromium found"
    else
        start_server "$DEVICE" 127.0.0.1:0
        cdp_dom / 1280x800 "document.querySelector('.pill.open') && (document.querySelector('output[aria-label=model]') || {}).textContent === 'CM4'" \
            || die "browser never reached open"
        grep -q 'class="pill open">open<' "$tmp/dom.html" || die "browser never reached open"
        for p in systemDescription cpuTemperature model ledOn; do
            grep -q "<td class=\"name\">$p<" "$tmp/dom.html" || die "browser page lacks $p"
        done
        grep -q '<output aria-label="model">CM4</output>' "$tmp/dom.html" || die "model value not rendered"
        stop_server
        echo "ok: auto page renders live in headless Chrome"

        # A number nobody typed is no 0: the method is not called.
        start_server fixtures/auto-args.qml 127.0.0.1:0
        cdp_dom / 1280x800 "(function () {
                var w = window, i = document.querySelector('.method input'), out = document.querySelector('.method .result');
                if (!i || !document.querySelector('.pill.open')) return false;
                var call = function (v) { i.value = v; document.querySelector('.method button').click(); };
                if (!w.__s) { w.__s = 1; call(' '); w.__no = out.textContent; call('x'); w.__no += out.textContent; call('3'); }
                return w.__no.indexOf('not a number') > 0 && out.textContent.indexOf('moved 3') > 0;
            })()" || die "auto page: a method with a number missing"
        grep -q '"args":\[\(0\|null\)\]' "$tmp/srv.log" && die "auto page called the method with no number"
        stop_server
        echo "ok: the auto page calls no method on a number nobody gave"

        # A credentialed device: the refused upgrade must turn into the login
        # form (probe -> 401 -> "required"), not an endless "reconnecting" veil.
        QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$DEVICE" 127.0.0.1:0
        cdp_dom / 1280x800 "document.querySelector('.pill.unauthorized')" \
            || die "browser status never reached unauthorized"
        grep -q '<form id="login">' "$tmp/dom.html" || die "browser did not offer the login form"
        # Logged in; then the logout request gets nowhere: the page must say so.
        cdp_dom / 1280x800 "(function () {
                var w = window, out = document.getElementById('logout'), open = document.querySelector('.pill.open');
                if (!w.__s && !document.getElementById('login').hidden) {
                    w.__s = 1;
                    document.getElementById('token').value = 's3cr3t';
                    document.querySelector('#login button').click();
                }
                if (w.__s === 1 && open && !out.hidden) {
                    w.__s = 2;
                    var real = XMLHttpRequest.prototype.open;
                    XMLHttpRequest.prototype.open = function (m, u) { real.call(this, m, u.replace(/^.*logout/, 'http://127.0.0.1:1/')); };
                    out.click();
                }
                return w.__s === 2 && open && !out.hidden && !out.disabled
                    && document.getElementById('error').textContent.indexOf('Still logged in') === 0;
            })()" || die "a logout the device never heard of looked like one"
        stop_server
        echo "ok: credentialed device shows the login form in headless Chrome; a failed logout is said"
    fi
fi

echo "OK"
