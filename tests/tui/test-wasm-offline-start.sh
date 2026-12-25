#!/usr/bin/env bash
# Offline start of the wasm phone-local home (plans/027-wui-local-home.md §3.A/§4):
# wui-wasm.html mounts IDBFS at QOREJS_DEVICE_CACHE before main(), and
# remote-state-host.js flushes the interface cache with WasmFs.persist(). One
# Chrome profile is reused across two Chrome runs, so a pass means the cache
# really reached IndexedDB and came back.
#
#   1. default dir (/idb): online visit renders; restart with the device DOWN
#      renders the app from the cache (`link: connecting…`);
#   2. a fresh profile with the device down renders nothing;
#   3. a custom ?env.QOREJS_DEVICE_CACHE=<deep dir> persists the same way;
#   4. ?env.QOREJS_DEVICE_CACHE= (empty) disables the cache;
#   5. ?env. accepts QOREJS_* names only and never the auth tokens;
#   6. pairing: an authz device's refusal shows the token form; a submitted
#      token is stored and the reload connects; a token the device later turns
#      down (cached start) is dropped and the form asks again;
#   7. device-served (build-wasm/web over https): no ?ws= ⇒ wss to the device
#      that served the page; on an authz device the own page logs in for a
#      cookie (wrong token refused, nothing kept in localStorage); a session
#      that expires while the link is up asks for a login on the next connect;
#   8. the same page with a TRUSTED cert installs a service worker and loads
#      (from it) while the device is down.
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

# The cache file is keyed by the device's host:port, so the device must come
# back on the SAME port — pick both ports up front.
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

# visit <profile> <extra-query> <until-js> <timeout-ms>: one Chrome run on a
# PERSISTENT profile (unlike chrome-cdp.sh's cdp_dom, which wipes it per call).
# CHROME_TLS: how Chrome treats the self-signed cert. The default flag also
# lets a service worker install, which a real click-through never does — §8
# models a TRUSTED cert with an SPKI pin instead.
# WASM_BYTES=1: before Chrome exits, record how many bytes of qorejs.wasm the
# page and the service worker each pulled over the network (resource timing
# transferSize: the full ~35 MB for a download, a few hundred for a 304) into
# $tmp/bytes ("<page> <worker>", "-" for a target that does not exist).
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

# Offline the device's values are empty, so match labels without the value
# (`model:`), never `label: ` — innerText drops the trailing space.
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
# QOREJS_* names only, never the auth tokens: the refused ones warn on the
# console, an accepted one doesn't.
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
# Submit once (the submit reloads; the reloaded page must then connect).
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
    # A session that expires while the link is up: the device checks the
    # cookie only at the upgrade, so it bites on the next connect — a 401 the
    # engine sees as a bare close. One visit: log in (marker in sessionStorage,
    # which survives the reload; stored as a string), connect, outlive the
    # 5 s TTL, then the device restarts. The page must ask for a login again.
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
# The service worker (wasm/sw.js) installs only from a trusted https origin:
# Chrome refuses it after a cert click-through. Trust is modelled by pinning
# the cert's SPKI (a valid chain, as a private CA or public cert would give).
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
    # One download, not two: the page fetched the wasm in full; the worker's
    # precache, registered after the engine loaded, revalidated it (304).
    # And small: web/ holds the size-optimized wasm (~8.4 MB) plus its gzip
    # sibling, which the device sends compressed (~2.7 MB on the wire).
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
