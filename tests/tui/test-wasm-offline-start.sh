#!/usr/bin/env bash
# The page of the wasm build without its device (plans/027-wui-local-home.md §3.A, §4). What it knows
# of the device is in IndexedDB, so the same Chrome profile is started twice.
#
#   1. it starts with the device, then without it
#   2. a new profile has nothing to show
#   3. another folder for the cache
#   4. no cache
#   5. ?env. takes QOREJS_* names, and no tokens
#   6. a device with logins asks for a token, keeps it, and asks again if it is refused later
#   7. a page that the device itself serves, over https: a login with a cookie, which can run out
#   8. with a certificate that is trusted, a service worker has that page when the device is off
#
# QOREJS_WEB_SMOKE=1, and needs a wasm build (QOREJS_WASM_DIR, default ../../build-wasm), Chrome
# and python3.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
WASM_DIR="${QOREJS_WASM_DIR:-../../build-wasm}"
DEVICE="../../examples/device/device.qml"
[ "${QOREJS_WEB_SMOKE:-}" = 1 ] || { echo "SKIP: set QOREJS_WEB_SMOKE=1 to run"; exit 0; }
[ -f "$WASM_DIR/wui-wasm.html" ] || { echo "SKIP: no wasm build in $WASM_DIR"; exit 0; }
chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
[ -n "$chrome" ] || { echo "SKIP: no Chrome/Chromium found"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d)
web_pid=""; dev_pid=""; fails=0
stop_dev() {
    [ -n "$dev_pid" ] && { kill "$dev_pid" 2>/dev/null; wait "$dev_pid" 2>/dev/null; }
    dev_pid=""
}
cleanup() {
    stop_dev
    [ -n "$web_pid" ] && kill "$web_pid" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT

# The cache is for a host and port, so the device has to come back on the same one.
free_port() { python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])'; }
web=$(free_port); dev=$(free_port)
python3 -m http.server "$web" --bind 127.0.0.1 --directory "$WASM_DIR" >"$tmp/web.log" 2>&1 &
web_pid=$!

start_dev() {
    env ${DEV_ENV:-} QOREJS_ALLOW_ORIGIN="http://127.0.0.1:$web" "$BIN" --serve-state "$DEVICE" "127.0.0.1:$dev" ${DEV_ARGS:-} >"$tmp/dev.log" 2>&1 &
    dev_pid=$!
    for _ in $(seq 1 50); do grep -q "127.0.0.1:$dev" "$tmp/dev.log" && return 0; sleep 0.1; done
    echo "FAIL: device never listened"; cat "$tmp/dev.log"; exit 1
}

# visit <profile> <extra-query> <until-js> <timeout-ms>: starts Chrome with that profile.
# CHROME_TLS: what it makes of the certificate. By default it takes any, and then installs a service
#   worker as well, which it does not after somebody has clicked a warning away: 8. has the key.
# WASM_BYTES=1: how much of qorejs.wasm the page and the service worker loaded, in $tmp/bytes as
#   "<page> <worker>", "-" if there is none. A few hundred bytes for a 304.
WASM_XFER="performance.getEntriesByType('resource').filter(function (e) {
    return /qorejs\\.wasm\$/.test(e.name); }).reduce(function (n, e) { return n + e.transferSize; }, 0)"
target_ws() {   # <devtools-port> <type> — the first target of that type
    curl -s "http://127.0.0.1:$1/json/list" | python3 -c 'import json,sys
t=[x for x in json.load(sys.stdin) if x.get("type")==sys.argv[1]]
print(t[0]["webSocketDebuggerUrl"] if t else "")' "$2"
}
wasm_bytes() {   # <devtools-port>
    local pg sw p="-" w="-"
    pg=$(target_ws "$1" page); sw=$(target_ws "$1" service_worker)
    [ -n "$pg" ] && p=$("$BIN" cdp-eval.js "$pg" "$WASM_XFER" | sed -n 's/^CDP VALUE //p')
    [ -n "$sw" ] && w=$("$BIN" cdp-eval.js "$sw" "$WASM_XFER" | sed -n 's/^CDP VALUE //p')
    echo "${p:--} ${w:--}" >"$tmp/bytes"
}
visit() {
    local prof="$tmp/prof-$1" cpid dport="" wsu rc
    mkdir -p "$prof"; rm -f "$prof/DevToolsActivePort"
    "$chrome" --headless=new --disable-gpu --no-sandbox --remote-debugging-port=0 ${CHROME_TLS:---ignore-certificate-errors} \
        --remote-allow-origins='*' --user-data-dir="$prof" about:blank >/dev/null 2>&1 &
    cpid=$!
    for _ in $(seq 1 100); do [ -s "$prof/DevToolsActivePort" ] && break; sleep 0.1; done
    dport=$(head -1 "$prof/DevToolsActivePort" 2>/dev/null)
    wsu=$(curl -s -X PUT "http://127.0.0.1:$dport/json/new?about:blank" \
          | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')
    timeout 60 "$BIN" chrome-cdp.js "$wsu" \
        "${PAGE_URL:-http://127.0.0.1:$web/wui-wasm.html?app=remote&ws=127.0.0.1:$dev}$2" \
        800x600 - "$3" "$4" >"$tmp/cdp.out" 2>&1
    rc=$?
    [ -n "${WASM_BYTES:-}" ] && wasm_bytes "$dport"
    sleep 2   # WasmFs.persist() is fire-and-forget: let the IDBFS sync land
    kill "$cpid" 2>/dev/null; wait "$cpid" 2>/dev/null
    return $rc
}

# Without the device the values are empty: look for `model:`, as innerText has no space at the end.
txt="document.body.innerText"
ONLINE="$txt.indexOf('link: connected') >= 0 && $txt.indexOf('cpu: ') >= 0"
OFFLINE="$txt.indexOf('link: connecting') >= 0 && $txt.indexOf('model:') >= 0"
RENDERED="$txt.indexOf('model:') >= 0"
expect() {   # <0|1 wanted-rc-is-success> <rc> <name>
    if { [ "$1" = 1 ] && [ "$2" = 0 ]; } || { [ "$1" = 0 ] && [ "$2" != 0 ]; }; then
        echo "ok: $3"
    else
        echo "FAIL: $3"; grep "^CDP" "$tmp/cdp.out"; [ -n "${SMOKE_DEBUG:-}" ] && { grep "^CONSOLE" "$tmp/cdp.out" | tail -8; grep -v temperatureAlarm "$tmp/dev.log" | tail -12; }; fails=$((fails + 1))
    fi
}

# --- 1. default cache dir -----------------------------------------------------
start_dev; visit A "" "$ONLINE" 20000;  expect 1 $? "default dir: online visit renders"
stop_dev;  visit A "" "$OFFLINE" 20000; expect 1 $? "default dir: offline restart renders from the cache"

# --- 2. no cache yet ----------------------------------------------------------
visit B "" "$RENDERED" 8000; expect 0 $? "fresh profile, device down: nothing renders"

# --- 3. custom (nested) cache dir ---------------------------------------------
q="&env.QOREJS_DEVICE_CACHE=/deep/cache/dir"
start_dev; visit C "$q" "$ONLINE" 20000;  expect 1 $? "custom dir: online visit renders"
stop_dev;  visit C "$q" "$OFFLINE" 20000; expect 1 $? "custom dir: offline restart renders from the cache"

# --- 4. cache disabled --------------------------------------------------------
q="&env.QOREJS_DEVICE_CACHE="
start_dev; visit D "$q" "$ONLINE" 20000;  expect 1 $? "cache off: online visit renders"
stop_dev;  visit D "$q" "$RENDERED" 8000; expect 0 $? "cache off: offline restart renders nothing"

# --- 5. ?env. knob filter -----------------------------------------------------
# What is refused is a warning on the console.
q="&env.QOREJS_REMOTE_TOKEN=x&env.QOREJS_REMOTE_PRINCIPAL_TOKEN=x&env.HOME=/x&env.QOREJS_REMOTE_LOG_PREFIX=zz."
start_dev; visit E "$q" "$ONLINE" 20000; expect 1 $? "env filter: page still renders"
stop_dev
for k in QOREJS_REMOTE_TOKEN QOREJS_REMOTE_PRINCIPAL_TOKEN HOME; do
    if grep -q "^CONSOLE warning ignored query knob: env\.$k\$" "$tmp/cdp.out"; then
        echo "ok: env filter refuses $k"
    else
        echo "FAIL: env filter let $k through"; fails=$((fails + 1))
    fi
done
if grep -q "ignored query knob: env\.QOREJS_REMOTE_LOG_PREFIX" "$tmp/cdp.out"; then
    echo "FAIL: env filter refused QOREJS_REMOTE_LOG_PREFIX"; fails=$((fails + 1))
else
    echo "ok: env filter accepts QOREJS_REMOTE_LOG_PREFIX"
fi

# --- 6. pairing -----------------------------------------------------------------
form="!document.getElementById('qore-pair').hidden"
msg="document.getElementById('qore-pair-msg').textContent"
DEV_ENV="QOREJS_REMOTE_TOKENS=ops:s3cr3t"
start_dev
visit P "" "$form && $msg.indexOf('needs a token') >= 0" 20000
expect 1 $? "pairing: an authz device's refusal shows the token form"
# Once: the page loads again, and has to connect then.
visit P "" "(function () {
    if ($form) {
        if (!window.__sent) { window.__sent = true;
            document.getElementById('qore-pair-token').value = 's3cr3t';
            document.getElementById('qore-pair').requestSubmit(); }
        return false;
    }
    return $ONLINE;
})()" 30000
expect 1 $? "pairing: the submitted token is stored and the reload connects"
stop_dev
DEV_ENV="QOREJS_REMOTE_TOKENS=ops:other"
start_dev
visit P "" "$form && $msg.indexOf('rejected') >= 0 && $txt.indexOf('model:') >= 0" 20000
expect 1 $? "pairing: a rejected stored token re-asks over the cached app"
visit P "" "$form && $msg.indexOf('needs a token') >= 0" 20000
expect 1 $? "pairing: the rejected token was dropped"
stop_dev; DEV_ENV=""

# --- 7. device-served page over https -------------------------------------------
if [ ! -f "$WASM_DIR/web/index.html" ]; then
    echo "SKIP: device-served (no $WASM_DIR/web — rebuild the wasm target)"
elif ! openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
        -days 1 -subj /CN=127.0.0.1 >/dev/null 2>&1; then
    echo "SKIP: device-served (no openssl)"
else
    TLS="QOREJS_TLS_CERT=$tmp/cert.pem QOREJS_TLS_KEY=$tmp/key.pem"
    DEV_ARGS="--web-root $WASM_DIR/web"
    PAGE_URL="https://127.0.0.1:$dev/"
    DEV_ENV="$TLS"
    start_dev
    visit S "" "$ONLINE && decodeURIComponent(location.search).indexOf('ws=wss://127.0.0.1:$dev') >= 0" 30000
    expect 1 $? "device-served: the https page talks wss to the device that served it"
    stop_dev
    DEV_ENV="$TLS QOREJS_REMOTE_TOKENS=ops:s3cr3t"
    start_dev
    go="document.getElementById('qore-pair-go').textContent"
    visit T "" "$form && $msg.indexOf('needs a token') >= 0 && $go === 'Log in'" 20000
    expect 1 $? "device-served authz: the own page asks for a login"
    submit() {   # <token> — fill and submit the form once per page load
        printf '%s' "if ($form && !window.__sent) { window.__sent = true;
            document.getElementById('qore-pair-token').value = '$1';
            document.getElementById('qore-pair').requestSubmit(); }"
    }
    visit T "" "(function () { $(submit nope) return $msg === 'Wrong token.'; })()" 20000
    expect 1 $? "device-served authz: a wrong token is refused by the login"
    visit T "" "(function () { $(submit s3cr3t) return $ONLINE; })()" 30000
    expect 1 $? "device-served authz: the login sets the cookie and the reload connects"
    visit T "" "$ONLINE && localStorage.length === 0" 30000
    expect 1 $? "device-served authz: the cookie carries a new visit; no token in localStorage"
    stop_dev
    # A cookie is checked when a socket opens. So: log in, stay longer than the 5 s, and the device
    # restarts. sessionStorage outlives the reload.
    DEV_ENV="$TLS QOREJS_REMOTE_TOKENS=ops:s3cr3t QOREJS_WEB_SESSION_TTL=5 QOREJS_WEB_SECRET=k-exp"
    start_dev
    visit U "" "(function () {
        if ($form && $msg.indexOf('needs a token') >= 0 && sessionStorage.getItem('sent') !== '1') {
            sessionStorage.setItem('sent', '1');
            document.getElementById('qore-pair-token').value = 's3cr3t';
            document.getElementById('qore-pair').requestSubmit();
        }
        return $form && $msg.indexOf('expired') >= 0;
    })()" 45000 &
    vpid=$!
    for _ in $(seq 1 300); do grep -q 'via session cookie' "$tmp/dev.log" && break; sleep 0.1; done
    grep -q 'via session cookie' "$tmp/dev.log" || echo "(the page never connected by cookie)"
    sleep 6
    stop_dev; start_dev
    wait "$vpid"
    expect 1 $? "device-served authz: a session expired mid-link asks for a login on the next connect"
    stop_dev; DEV_ENV=""; DEV_ARGS=""; PAGE_URL=""
fi

# --- 8. device-served page loads while the device is down ------------------------
# Chrome installs one only from an https page it trusts, here by the key of the certificate.
if [ ! -f "$WASM_DIR/web/sw.js" ]; then
    echo "SKIP: offline page load (no $WASM_DIR/web/sw.js — rebuild the wasm target)"
elif ! openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key8.pem" -out "$tmp/cert8.pem" \
        -days 1 -subj /CN=127.0.0.1 -addext subjectAltName=IP:127.0.0.1 >/dev/null 2>&1; then
    echo "SKIP: offline page load (no openssl)"
else
    spki=$(openssl x509 -in "$tmp/cert8.pem" -pubkey -noout | openssl pkey -pubin -outform der \
           | openssl dgst -sha256 -binary | base64)
    CHROME_TLS="--ignore-certificate-errors-spki-list=$spki"
    DEV_ENV="QOREJS_TLS_CERT=$tmp/cert8.pem QOREJS_TLS_KEY=$tmp/key8.pem"
    DEV_ARGS="--web-root $WASM_DIR/web"
    PAGE_URL="https://127.0.0.1:$dev/"
    sw="document.documentElement.getAttribute('data-sw') === 'ready'"
    start_dev
    WASM_BYTES=1 visit W "" "$ONLINE && $sw" 30000
    expect 1 $? "offline page: online visit installs the service worker"
    # Loaded once: the worker got a 304. And small, 2.7 MB: compressed, and built for size.
    read -r pb wb <"$tmp/bytes"
    if [ "$pb" != - ] && [ "$wb" != - ] && [ "$pb" -gt 1000000 ] && [ "$pb" -lt 4000000 ] \
       && [ "$wb" -lt 100000 ]; then
        echo "ok: offline page: first visit downloads qorejs.wasm once, gzipped (page $pb B, worker $wb B)"
    else
        echo "FAIL: offline page: qorejs.wasm transfer page=$pb B worker=$wb B"; fails=$((fails + 1))
    fi
    stop_dev
    visit W "" "$OFFLINE" 30000
    expect 1 $? "offline page: device down, the page loads from the worker and renders the cached app"
    visit X "" "$RENDERED" 8000
    expect 0 $? "offline page: a fresh profile with the device down gets nothing"
    DEV_ENV=""; DEV_ARGS=""; PAGE_URL=""; CHROME_TLS=""
fi

[ "$fails" = 0 ] || { echo "$fails check(s) failed"; exit 1; }
echo "ALL PASS"
