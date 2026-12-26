#!/usr/bin/env bash
# requires: network sql httpserver
# WUI rung 1, slice 1 — `qorejs --serve-web`: a Wui document rendered by a
# browser over the tree-sync (plans/020-wui.md §8 steps 2–4, §11.2).
#
#   1. the element files are what codegen.js makes of wui-schema.json;
#   2. the HTTP surface: the shell at /, the patcher, --web-root assets — and
#      nothing else (the document itself is never served);
#   3. startup refuses a document that does not compile;
#   4. the patcher, run in qorejs against a fake DOM (wui-dom-check.js dom):
#      first dump, events, debounced write-back without echo, Enter payload +
#      server-wins epoch, checkbox, visible, disabled, destroy -> rm, and a
#      second connection getting its own instance;
#   5. a hostile raw client against the §9.9b whitelist (… hostile);
#   6. a credentialed host: login cookie -> Page.principal (… login);
#   7. a document not rooted in a Page is refused per connection, and the
#      shipped example renders;
#   8. the keyed Repeater (… list): frames per update kind, DOM node identity,
#      focus(), duplicate keys, count + unkeyed models — and TodoMVC (… todo,
#      examples/wui/todo.qml), whose edit-in-place row surviving other rows'
#      updates is the plans/020-wui.md §6.5 acceptance test;
#   9. Router/Route/Viewport, hash and path mode, incl. the deep-link shell
#      fallback (… route / path); a tab resuming its session within the grace
#      period — drafts, focus, caret back, a server write during the outage
#      wins — a frozen client's silent socket taken over (… hold / takeover),
#      and a fresh instance after the grace period (… grace); two viewers of a
#      --broadcast document (… broadcast); Dialog/showModal (§9.15a); examples/wui/dashboard.qml in both
#      modes (… dashboard);
#  10. QOREJS_WEB_SMOKE=1: the fixture, TodoMVC, a path-mode deep link and the
#      dashboard (phone + desktop) in a real headless Chrome, over CDP — and
#      the server-rendered page hydrated, resumed and reload-resumed there;
#      the dashboard under --broadcast: the kill dialog, the chart pick, a
#      per-viewer route kept across a reload (§9.15a/§9.18a);
#  11. server-side first paint (§9.13b, … ssr / ssr-path / ssr-hash /
#      ssr-broadcast): the page request carries the document, hydration adopts
#      it in place, the socket resumes the rendered session, reload-resume by
#      cookie, deep link + remembered breakpoint, a hash route by the
#      remembered location (a stale guess veiled until env), broadcast;
#      --no-ssr, a login host without and
#      with its cookie, and the DNS-rebinding refusal get the empty shell;
#      the render budget: only a navigation is rendered (not curl's */*, a
#      fetch, a prefetch, a HEAD), at most 4 unclaimed per peer and half of
#      QOREJS_MAX_SESSIONS in all, claimed renders freeing their slot;
#  12. the §9.6a one-thread hazard, characterized (… stall): tab B's round trip
#      waits out tab A's synchronous handler.
#  13. the client-script language floor (docs/wui/spec.md §3.2, … floor): the
#      host compiles every named script (V4 parse, never run) and warns on
#      out-of-floor syntax — in-floor scripts stay silent, the document serves.
#  14. the local Device back (--device, plans/027-wui-local-home §2/§4, … devhome):
#      `import Device` bridged in-process to a device document — live state,
#      method Promise, signal forwarding, `_` members hidden; a broken device
#      document fails at startup.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
APP="fixtures/wui-app.qml"
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d)
srv_pid=""
hold_pid=""
cleanup() {
    [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null
    [ -n "$hold_pid" ] && { kill -CONT "$hold_pid"; kill "$hold_pid"; } 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT
die() { echo "FAIL: $*"; [ -f "$tmp/srv.log" ] && sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

start_server() {
    : >"$tmp/srv.log"
    "$BIN" --serve-web "$@" >"$tmp/srv.log" 2>&1 &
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
get() {
    local out
    out=$(curl -s --path-as-is -o "$tmp/body" -w '%{http_code} %{content_type}' "http://127.0.0.1:$port$1")
    code=${out%% *}; ctype=${out#* }
}
page() {    # <path> [curl args...] — a page load as a browser asks for it
    local p="$1"; shift
    curl -s -o "$tmp/body" -H 'Accept: text/html' "$@" "http://127.0.0.1:$port$p"
}
rendered() { grep -q 'data-wid' "$tmp/body"; }
check() {   # <mode> <marker> [args...]
    local m="$1" want="$2"; shift 2
    local out
    out=$(timeout 40 "$BIN" wui-dom-check.js "$m" "127.0.0.1:$port" "$@" 2>&1)
    printf '%s\n' "$out" | grep '^PASS' | sed 's/^/  /'
    printf '%s' "$out" | grep -q "$want" || { echo "$out"; die "$m: no '$want'"; }
}

# --- 1. codegen ------------------------------------------------------------------
"$BIN" ../../lib/wui/codegen.js --check || die "element files are stale"
echo "ok: element files match wui-schema.json"

# --- 2. HTTP surface ---------------------------------------------------------------
mkdir -p "$tmp/web"
echo 'body{}' >"$tmp/web/app.css"
start_server "$APP" 127.0.0.1:0 --web-root "$tmp/web"
get /
[ "$code" = 200 ] && [[ "$ctype" == text/html* ]] || die "/ -> $code $ctype"
grep -q '/_qore/wui.js' "$tmp/body" || die "/ is not the Wui shell"
get /_qore/wui.js
[ "$code" = 200 ] && [[ "$ctype" == *javascript* ]] || die "patcher -> $code $ctype"
get /app.css
[ "$code" = 200 ] || die "--web-root asset -> $code"
get /wui-app.qml
[ "$code" != 200 ] || die "the document source was served"
get /_qore/session
grep -q '"auth":"none"' "$tmp/body" || die "zero-config session: $(cat "$tmp/body")"
echo "ok: shell, patcher and web-root assets served; the document is not"

# --- 4./5. the patcher and the whitelist ---------------------------------------------
check dom 'DOM OK'
check hostile 'HOSTILE OK'
grep -q 'unhandled event' "$tmp/srv.log" || die "rule-2 refusal not logged"
grep -q 'closing the connection' "$tmp/srv.log" || die "rule-6 close not logged"
stop_server
echo "ok: tree-sync, events, input-owned values, isolation, whitelist"

# --- 3. startup refuses a broken document --------------------------------------------
echo 'import Wui; Page { Nope {} }' >"$tmp/broken.qml"
out=$(timeout 10 "$BIN" --serve-web "$tmp/broken.qml" 127.0.0.1:0 2>&1); rc=$?
[ "$rc" -ne 0 ] || die "started with a broken document"
printf '%s' "$out" | grep -q 'could not load' || { echo "$out"; die "no load error"; }
printf '%s' "$out" | grep -q '^serving ' && die "printed the readiness line for a broken document"
echo "ok: a document that does not compile fails startup"

# --- 6. login --------------------------------------------------------------------------
QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$APP" 127.0.0.1:0
grep -q '(login required)' "$tmp/srv.log" || die "web line does not say login is required"
curl -s -o /dev/null -c "$tmp/jar" -X POST -H "Origin: http://127.0.0.1:$port" \
     -H 'Content-Type: application/json' --data '{"token":"s3cr3t"}' \
     "http://127.0.0.1:$port/_qore/login"
cookie=$(awk '$6 ~ /^qore_session_/ { print $6 "=" $7 }' "$tmp/jar" | tail -1)
[ -n "$cookie" ] || die "no session cookie"
check login 'LOGIN OK' "$cookie"
stop_server
echo "ok: login cookie -> Page.principal; no cookie -> unauthorized"

# --- 7. a non-Page root ----------------------------------------------------------------
echo 'import QtQml; QtObject {}' >"$tmp/plain.qml"
start_server "$tmp/plain.qml" 127.0.0.1:0
timeout 20 "$BIN" wui-dom-check.js dom "127.0.0.1:$port" >/dev/null 2>&1
grep -q 'not rooted in a Wui Page' "$tmp/srv.log" || die "non-Page root not refused"
stop_server
echo "ok: a document not rooted in a Page is refused"

# --- 7b. the shipped example renders ------------------------------------------------
start_server ../../examples/wui/hello.qml 127.0.0.1:0 --web-root ../../examples/wui/web
out=$(timeout 20 "$BIN" wui-dom-check.js render "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'TITLE Hello, Wui' || { echo "$out"; die "example title"; }
printf '%s' "$out" | grep -q 'Hello, world' || { echo "$out"; die "example h1"; }
stop_server
echo "ok: examples/wui/hello.qml renders"

# --- 8. keyed Repeater + TodoMVC --------------------------------------------------------
start_server fixtures/wui-list.qml 127.0.0.1:0
check list 'LIST OK'
grep -q "Repeater key '2' appears twice" "$tmp/srv.log" || die "duplicate key not warned"
grep -q 'refused inbound' "$tmp/srv.log" && die "an event for a row just removed was counted as a violation"
stop_server
start_server ../../examples/wui/todo.qml 127.0.0.1:0 --web-root ../../examples/wui/web
check todo 'TODO OK'
stop_server
echo "ok: keyed Repeater; TodoMVC incl. edit-in-place surviving other rows"

# --- 8b. client hooks ----------------------------------------------------------------------
start_server fixtures/wui-hooks.qml 127.0.0.1:0
check hooks 'HOOKS OK'
check hooks-hostile 'HOOKS-HOSTILE OK'
grep -q "hook frame for <div> without a hook" "$tmp/srv.log" || die "hook frame on an unhooked node not refused"
grep -q "'dummyChanged' is not a hook signal" "$tmp/srv.log" || die "a NOTIFY via hook not refused"
grep -q "unhandled hook signal 'ignored'" "$tmp/srv.log" || die "an unhandled hook signal not refused"
stop_server

# --- 8b'. capability elements (§9.12a) --------------------------------------------------------
start_server fixtures/wui-capabilities.qml 127.0.0.1:0
check caps 'CAPS OK'
grep -q "hook signal" "$tmp/srv.log" && die "a capability hook frame was refused"
stop_server
start_server fixtures/wui-capabilities-bcast.qml 127.0.0.1:0 --broadcast
check caps-bcast 'CAPS-BCAST OK'
[ "$(grep -c 'PositionSource on a broadcast page' "$tmp/srv.log")" = 1 ] || die "the broadcast PositionSource did not log exactly one line"
stop_server
start_server ../../examples/wui/capabilities.qml 127.0.0.1:0 --web-root ../../examples/wui/web
out=$(timeout 20 "$BIN" wui-dom-check.js render "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'TITLE capabilities' || { echo "$out"; die "capabilities example title"; }
printf '%s' "$out" | grep -q 'Copy (click-bound)' || { echo "$out"; die "capabilities example body"; }
grep -q "uses capability elements" "$tmp/srv.log" && die "a localhost bind warned about insecure capabilities"
stop_server
start_server ../../examples/wui/field-log.qml 127.0.0.1:0 --web-root ../../examples/wui/web
out=$(timeout 20 "$BIN" wui-dom-check.js render "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'TITLE field log' || { echo "$out"; die "field-log example title"; }
printf '%s' "$out" | grep -q 'Start tracking' || { echo "$out"; die "field-log example body"; }
stop_server
echo "ok: capability elements — Clipboard, Notification, SoundEffect, PositionSource; permission/hidden/disconnect/resume, insecure; broadcast routing"

# --- 8c. modal dialog (§9.15a) -------------------------------------------------------------
start_server fixtures/wui-vocab.qml 127.0.0.1:0
check vocab 'VOCAB OK'
stop_server
echo "ok: SVG namespace from the parent, Details write-back, Progress/Meter, SVG first paint"
start_server fixtures/wui-dialog.qml 127.0.0.1:0 --broadcast
check dialog 'DIALOG OK'
grep -q "showModal()/close() are for <dialog>" "$tmp/srv.log" || die "a showModal() on a non-dialog not refused"
stop_server
start_server ../../examples/wui/hooks.qml 127.0.0.1:0 --web-root ../../examples/wui/web
out=$(timeout 20 "$BIN" wui-dom-check.js render "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'TITLE hooks' || { echo "$out"; die "hooks example title"; }
printf '%s' "$out" | grep -q 'click the chart' || { echo "$out"; die "hooks example body"; }
stop_server
echo "ok: client hooks — lifecycle, emit, push, rule 7; examples/wui/hooks.qml renders"

# --- 9. routing, resume, broadcast -------------------------------------------------------
start_server fixtures/wui-route.qml 127.0.0.1:0
check route 'ROUTE OK'
grep -q 'bad location' "$tmp/srv.log" || die "an oversized location was not refused"
grep -q 'bad breakpoint' "$tmp/srv.log" || die "an out-of-range breakpoint was not refused"
stop_server
start_server fixtures/wui-route-path.qml 127.0.0.1:0
check path 'ROUTE OK'
out=$(curl -s -o "$tmp/body" -w '%{http_code}' -H 'Accept: text/html' "http://127.0.0.1:$port/todo/3?q=x")
[ "$out" = 200 ] && grep -q '/_qore/wui.js' "$tmp/body" || die "deep link did not get the shell ($out)"
out=$(curl -s -o /dev/null -w '%{http_code}' -H 'Accept: text/css' "http://127.0.0.1:$port/missing.css")
[ "$out" = 404 ] || die "a missing stylesheet got $out, not 404"
stop_server
echo "ok: Router (hash + path, deep link), Route, Viewport"

start_server "$APP" 127.0.0.1:0
check resume 'RESUME OK'
grep -q 'w1 resumed' "$tmp/srv.log" || die "no resume logged"
stop_server
# A blip the server has not noticed: the old socket is open but silent (its
# client frozen). A resume pings it, hears nothing, and takes over.
start_server "$APP" 127.0.0.1:0
"$BIN" wui-dom-check.js hold "127.0.0.1:$port" >"$tmp/hold.log" 2>&1 &   # no `timeout`: SIGSTOP must reach qorejs
hold_pid=$!
for _ in $(seq 1 100); do grep -q '^SID ' "$tmp/hold.log" && break; sleep 0.05; done
sid=$(sed -n 's/^SID //p' "$tmp/hold.log")
[ -n "$sid" ] || { cat "$tmp/hold.log"; die "hold client printed no session id"; }
kill -STOP "$hold_pid"
check takeover 'TAKEOVER OK' "$sid"
kill -CONT "$hold_pid"; kill "$hold_pid" 2>/dev/null; wait "$hold_pid" 2>/dev/null; hold_pid=""
grep -q 'taken over' "$tmp/srv.log" || die "takeover not logged"
stop_server
QOREJS_WEB_GRACE=1 start_server "$APP" 127.0.0.1:0
check grace 'GRACE OK'
grep -q 'ended (no reconnect)' "$tmp/srv.log" || die "grace expiry not logged"
stop_server
start_server "$APP" 127.0.0.1:0 --broadcast
grep -q ', broadcast' "$tmp/srv.log" || die "broadcast not announced"
check broadcast 'BROADCAST OK'
stop_server
echo "ok: resume within the grace period, fresh after it; broadcast"

start_server ../../examples/wui/dashboard.qml 127.0.0.1:0 --web-root ../../examples/wui/web
check dashboard 'DASHBOARD OK'
stop_server
# §9.18a: per-viewer navigation under --broadcast — the union registry, each
# peer's stream a projection of it.
start_server fixtures/wui-peerroute.qml 127.0.0.1:0 --broadcast
check peerroute 'PEERROUTE OK'
grep -q "not in this viewer's view" "$tmp/srv.log" || die "the cross-view write was not refused"
# SSR: a deep path renders ITS OWN projection (the request's href joins the
# union for the render, the document's path untouched).
page /other
grep -q 'other ticks' "$tmp/body" || die "a deep path did not render its own route under broadcast"
grep -q 'home ticks' "$tmp/body" && die "another viewer's route rendered too"
page /
grep -q 'home ticks' "$tmp/body" || die "the overview did not render under broadcast"
stop_server
echo "ok: §9.18a per-viewer navigation — the union registry, projected streams, SSR per path"
start_server ../../examples/wui/dashboard.qml 127.0.0.1:0 --web-root ../../examples/wui/web --broadcast
out=$(timeout 20 "$BIN" wui-dom-check.js render "127.0.0.1:$port" 2>&1)
printf '%s' "$out" | grep -q 'TITLE .* — dashboard' || { echo "$out"; die "dashboard title"; }
printf '%s' "$out" | grep -q '1 viewer' || { echo "$out"; die "dashboard viewer count"; }
stop_server
echo "ok: examples/wui/dashboard.qml, per tab and broadcast"

# --- 11. server-side first paint --------------------------------------------------------
start_server "$APP" 127.0.0.1:0
check ssr 'SSR OK'
grep -q 'w1 resumed' "$tmp/srv.log" || die "the rendered session was not resumed by its socket"
grep -q 'rendered again (a reload)' "$tmp/srv.log" || die "no reload render"
stop_server
start_server fixtures/wui-route-path.qml 127.0.0.1:0
check ssr-path 'SSR-PATH OK'
stop_server
start_server fixtures/wui-route-hash.qml 127.0.0.1:0
check ssr-hash 'SSR-HASH OK'
stop_server
start_server "$APP" 127.0.0.1:0 --broadcast
check ssr-broadcast 'SSR-BROADCAST OK'
stop_server
start_server "$APP" 127.0.0.1:0 --no-ssr
page /
rendered && die "--no-ssr rendered the document"
grep -q '"ssr":false' "$tmp/body" || die "--no-ssr boot"
grep -q 'no server render' "$tmp/srv.log" || die "--no-ssr not announced"
grep -q ' rendered' "$tmp/srv.log" && die "--no-ssr made a session for a page request"
stop_server
QOREJS_REMOTE_TOKENS="ops:s3cr3t" start_server "$APP" 127.0.0.1:0
page /
rendered && die "a login host rendered the document without a session"
curl -s -o /dev/null -c "$tmp/jar" -X POST -H "Origin: http://127.0.0.1:$port" \
     -H 'Content-Type: application/json' --data '{"token":"s3cr3t"}' \
     "http://127.0.0.1:$port/_qore/login"
cookie=$(awk '$6 ~ /^qore_session_/ { print $6 "=" $7 }' "$tmp/jar" | tail -1)
page / -H "Cookie: $cookie"
grep -q '>principal=ops<' "$tmp/body" || die "the logged-in page request did not render for ops"
page / -H "Cookie: $cookie" -H "Origin: http://evil.example"
rendered && die "a foreign Origin got the document"
stop_server
echo "ok: server-side first paint — render, hydrate, resume, reload, deep link, broadcast, refusals"

# --- 11b. the SSR budget: an engine only for a browser's page load, capped ----------------
QOREJS_MAX_SESSIONS=10 start_server "$APP" 127.0.0.1:0
curl -s -o "$tmp/body" "http://127.0.0.1:$port/"
rendered && die "curl's */* got a server render"
page / -H 'Sec-Fetch-Mode: cors'
rendered && die "a fetch() got a server render"
page / -H 'Sec-Fetch-Mode: navigate' -H 'Sec-Purpose: prefetch'
rendered && die "a prefetch got a server render"
curl -s -o /dev/null -I -H 'Accept: text/html' "http://127.0.0.1:$port/"
grep -q ' rendered' "$tmp/srv.log" && die "a non-navigation made a session"
stop_server
# 10 engines: at most 5 renders waiting for their socket, at most 4 per peer
# (the loopback answers any 127/8 source address).
QOREJS_MAX_SESSIONS=10 start_server "$APP" 127.0.0.1:0
for i in 1 2 3 4; do
    page / -H 'Sec-Fetch-Mode: navigate'
    rendered || die "navigation $i (within budget) not rendered"
done
page / -H 'Sec-Fetch-Mode: navigate'
rendered && die "a 5th unclaimed render from one peer"
page / --interface 127.0.0.2
rendered || die "another peer refused by the first one's cap"
stop_server
# 6 engines: 3 renders waiting in all. A claimed render frees its slot, and
# sockets still find room at the cap.
QOREJS_MAX_SESSIONS=6 start_server "$APP" 127.0.0.1:0
page / --interface 127.0.0.1
sid=$(grep -o '"session":"[0-9a-f]\{32\}"' "$tmp/body" | cut -d'"' -f4)
[ -n "$sid" ] || die "no session id in the page"
page / --interface 127.0.0.1; rendered || die "render 2 not rendered"
page / --interface 127.0.0.2; rendered || die "render 3 not rendered"
page / --interface 127.0.0.2
rendered && die "a render past the overall budget (half of QOREJS_MAX_SESSIONS)"
check claim 'CLAIM OK' "$sid"
page / --interface 127.0.0.2
rendered || die "a claimed render did not free its slot"
check dom 'DOM OK'
stop_server
echo "ok: SSR budget — navigations only; 4 waiting per peer, half the engines in all; claims free slots"

# --- 12. the one-thread stall (§9.6a), characterized -----------------------------------
# Not a feature: the documented hazard, pinned so a threading change shows up
# here (the assertion flips to "B stays near idle"). Numbers: wui-stall-probe.sh.
start_server fixtures/wui-stall.qml 127.0.0.1:0
check stall "STALL OK" 20000
stop_server
echo "ok: one thread — a tab's synchronous handler stalls the other tabs"

# --- 10. real browser, opt-in ------------------------------------------------------------
# Driven over the DevTools protocol in real time (chrome-cdp.sh / chrome-cdp.js).
. ./chrome-cdp.sh
if [ "${QOREJS_WEB_SMOKE:-}" = 1 ]; then
    chrome=$(command -v google-chrome chromium chromium-browser 2>/dev/null | head -1)
    if [ -z "$chrome" ]; then
        echo "SKIP: QOREJS_WEB_SMOKE=1 but no Chrome/Chromium found"
    else
        start_server "$APP" 127.0.0.1:0
        cdp_dom / 1280x800 || die "browser never reached open"
        grep -q '<h1 data-k="title">clicks=0 draft=seed</h1>' "$tmp/dom.html" || die "h1 not rendered"
        grep -q '<p data-k="shown" class="note big" style="display: none;">' "$tmp/dom.html" \
            || die "visible:false not rendered as display:none"
        grep -q '<input data-k="flag" type="checkbox">' "$tmp/dom.html" || die "enum type not applied"
        grep -q '<title>fixture</title>' "$tmp/dom.html" || die "document title"
        grep -q '<p data-k="rich">lead <b>bold</b> <a>bad</a> <a href="https://example.com/?a=1&amp;b=2" class="ext">ok</a>' \
            "$tmp/dom.html" || die "html not rendered as sanitized markup"
        grep -q 'alert(1)' "$tmp/dom.html" && die "html let a script/handler through"
        # Server-rendered (§9.13b): a fresh profile has no stored session, so a
        # resumed first connect can only be the page's own; hydration leaves no
        # stamp behind. Then a click, a reload: the page request renders the
        # SAME session (the pagehide cookie), still clicks=1.
        cdp_dom / 1280x800 "(function () {
                var s = sessionStorage, h = document.querySelector('h1[data-k=title]');
                if (!window.wui || wui.status !== 'open' || !h) return false;
                if (!s.__step) {
                    if (!wui._resumed || document.querySelector('[data-wid],[data-wui-sheet]')) return false;   // (times out)
                    s.__step = '1'; document.querySelector('[data-k=inc]').click(); return false;
                }
                if (s.__step === '1') {
                    if (h.textContent !== 'clicks=1 draft=seed') return false;
                    s.__step = '2'; s.__sid = wui._sid; location.reload(); return false;
                }
                return h.textContent === 'clicks=1 draft=seed' && wui._sid === s.__sid && wui._resumed;
            })()" || die "server-rendered page: hydration, resume or reload-resume failed in Chrome"
        grep -q 'rendered again (a reload)' "$tmp/srv.log" || die "Chrome's reload did not present the resume cookie"
        stop_server
        echo "ok: the fixture renders in headless Chrome, server-rendered and reload-resumed"

        # What a browser does by itself: its own form of a value is never written
        # back, not even after a reconnect; an unknown option shows blank; the radio
        # button turned off is told; controls in a clickable element work.
        start_server fixtures/wui-browser.qml 127.0.0.1:0
        cdp_dom / 1280x800 "(function () {
                var w = window, k = function (n) { return document.querySelector('[data-k=' + n + ']'); };
                if (!w.wui || !k('state') || w.wui.status !== 'open') return false;
                var state = k('state').textContent;
                if (!w.__s) {
                    w.__first = [state, k('range').value, k('color').value, k('select').value, getComputedStyle(k('row')).getPropertyValue('--Accent')].join('|');
                    w.__s = 1; w.__sid = w.wui._sid; w.wui._ws.close(); return false;
                }
                if (w.__s === 1) {
                    if (w.wui._sid !== w.__sid || !w.wui._resumed) return false;
                    w.__second = state;
                    k('r2').click(); k('label').click(); k('link').click(); k('more').click();
                    w.__s = 2; return false;
                }
                console.log('BROWSER', w.__first, '/', w.__second, '/', state, '/', k('select').value, location.hash);
                return w.__first === '137,,c,true,false,false,0,|140|#000000||red' && w.__second === '137,,c,true,false,false,0,'
                    && state === '137,,c,false,true,true,2,' && k('select').value === 'c' && k('box').checked && location.hash === '#there';
            })()" || { grep BROWSER "$tmp/cdp.out" | tail -1; die "what the browser does by itself"; }
        stop_server
        echo "ok: Chrome's own values, options, ticks and links"

        start_server ../../examples/wui/todo.qml 127.0.0.1:0 --web-root ../../examples/wui/web
        cdp_dom / 1280x800 || die "TodoMVC never reached open"
        grep -q '<section class="todoapp">' "$tmp/dom.html" || die "TodoMVC not rendered"
        grep -q '<input class="new-todo" placeholder="What needs to be done?">' "$tmp/dom.html" \
            || die "new-todo input"
        grep -q '<link rel="stylesheet" href="todo.css">' "$tmp/dom.html" || die "todo.css link"
        # A dropped socket (window.wui is the shell's app): the resumed re-dump
        # is adopted, so the focused input is the SAME element, never blurred,
        # its draft and caret untouched.
        cdp_dom / 1280x800 "(function () {
                var w = window, i = document.querySelector('.new-todo');
                if (!i || !w.wui || w.wui.status !== 'open' && !w.__s) return false;
                if (!w.__s) {
                    w.__s = 1; w.__seen = []; w.__blur = 0; w.__el = i;
                    w.wui.on('status', function (s) { w.__seen.push(s); });
                    i.addEventListener('blur', function () { w.__blur++; });
                    i.focus(); i.value = 'half';
                    i.dispatchEvent(new Event('input', { bubbles: true }));
                    i.setSelectionRange(2, 2);
                    w.wui._ws.close();
                    return false;
                }
                return w.__seen.indexOf('open') >= 0 && w.wui.status === 'open'
                    && document.querySelector('.new-todo') === w.__el && document.activeElement === w.__el
                    && w.__el.value === 'half' && w.__el.selectionStart === 2 && w.__blur === 0;
            })()" || die "TodoMVC: the focused draft did not survive a reconnect in place"
        stop_server
        echo "ok: TodoMVC renders in headless Chrome; a reconnect keeps the focused draft in place"

        # Still on todo.qml — a hash route under a reload (§11.11 "Hash
        # routes"): the tab leaves its href in wui_loc_<port>, and the page
        # request renders THAT route: the first paint after the reload is the
        # Active filter on the same session, not the default one.
        start_server ../../examples/wui/todo.qml 127.0.0.1:0 --web-root ../../examples/wui/web
        # NB: sessionStorage values are STRINGS — compare phases quoted.
        cdp_dom / 1280x800 "(function () {
                var w = window, s = sessionStorage, i = document.querySelector('.new-todo');
                if (!i || !w.wui || w.wui.status !== 'open' && !s.__h) return false;
                var b = document.querySelectorAll('.toggle').length;
                // One todo per round trip (a same-tick double Enter races the
                // server's deliberate value clear, §9.1a — no human types that).
                if (!s.__h) { s.__h = '1'; s.__sid = w.wui._sid; s.__t = 'one'; }
                if (s.__t) {
                    if (b !== Number(s.__h) - 1) return false;
                    i.value = s.__t; i.dispatchEvent(new Event('input', { bubbles: true }));
                    i.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true }));
                    s.__t = s.__h === '1' ? 'two' : ''; s.__h = String(Number(s.__h) + 1);
                    return false;
                }
                if (s.__h === '3') {
                    if (b !== 2) return false;
                    document.querySelectorAll('.toggle')[0].click(); s.__h = '4';
                    return false;
                }
                if (s.__h === '4') {
                    if (!document.querySelector('li.completed')) return false;
                    s.__h = '5'; document.querySelector('a[href=\"#/active\"]').click();
                    return false;
                }
                if (s.__h === '5') {
                    if (document.cookie.indexOf('%2Factive') < 0) return false;
                    s.__h = '6'; location.reload(); return false;
                }
                return w.wui.status === 'open' && w.wui._sid === s.__sid
                    && document.querySelectorAll('.todo-list li').length === 1
                    && document.querySelector('a.selected').getAttribute('href') === '#/active';
            })()" 30000 || die "hash route: the reload did not render the remembered filter"
        grep -q 'rendered again (a reload)' "$tmp/srv.log" || die "the hash-route reload did not render the session"
        stop_server
        echo "ok: a hash route reloads in headless Chrome — the remembered location renders"

        start_server fixtures/wui-route-path.qml 127.0.0.1:0
        cdp_dom '/todo/3?q=x' 1280x800 || die "deep link never reached open"
        grep -q '<p data-k="todo">todo 3</p>' "$tmp/dom.html" || die "path-mode deep link not routed"
        grep -q '<span data-k="path">/todo/3?q=x</span>' "$tmp/dom.html" || die "path/query"
        stop_server
        echo "ok: a path-mode deep link routes in headless Chrome"

        # The dashboard on a phone, by deep link: the route renders, its relative
        # stylesheet still applies (the shell's <base href="/">), and Viewport
        # dropped the State column.
        start_server ../../examples/wui/dashboard.qml 127.0.0.1:0 --web-root ../../examples/wui/web
        cdp_dom /processes 390x800 \
            "document.querySelector('tbody tr') && getComputedStyle(document.querySelector('table')).borderCollapse === 'collapse'" \
            || die "dashboard deep link: no table, or dashboard.css did not apply"
        grep -q '<th style="display: none;">State</th>' "$tmp/dom.html" || die "narrow: State column kept"
        cdp_dom /proc/1 1280x800 "/ · 1$/.test(document.querySelector('h2') && document.querySelector('h2').textContent)" \
            || die "dashboard /proc/1 not routed"
        stop_server
        echo "ok: the dashboard deep-links (phone + desktop) in headless Chrome"

        # §9.15a + §9.18a on the dashboard, --broadcast + perViewer: the kill
        # confirm opens as a REAL <dialog> on the clicking viewer; the chart
        # card draws and picks; a tab keeps its own route across a reload (the
        # two-tab divergence itself is pinned by `peerroute` — one Chrome per
        # cdp_dom, so this is the single-tab form).
        start_server ../../examples/wui/dashboard.qml 127.0.0.1:0 --web-root ../../examples/wui/web --broadcast
        cdp_dom /proc/1 1280x800 "(function () {
                var w = window, s = sessionStorage;
                if (!w.wui || w.wui.status !== 'open') return false;
                var byText = function (t) {
                    return Array.prototype.filter.call(document.querySelectorAll('button'), function (b) {
                        return b.textContent === t; })[0];
                };
                var h2 = document.querySelector('h2');
                if (!h2 || !/ · 1$/.test(h2.textContent)) return false;
                if (!s.__d) {
                    s.__d = '1';
                    if (document.querySelector('dialog[open]')) return false;
                    byText('Kill…').click();
                    return false;
                }
                if (s.__d === '1') {
                    var dlg = document.querySelector('dialog');
                    if (!dlg || !dlg.open) return false;
                    s.__d = '2';
                    byText('Cancel').click();
                    return false;
                }
                return !document.querySelector('dialog[open]')
                    && byText('Kill…') && byText('Kill…').disabled === false;
            })()" 30000 || die "dashboard broadcast: the kill dialog did not open/cleanly close"
        cdp_dom / 1280x800 "(function () {
                var w = window;
                if (!w.wui || w.wui.status !== 'open') return false;
                var c = document.querySelector('canvas');
                if (!c) return false;
                var pts = JSON.parse(c.getAttribute('data-points') || '[]');
                if (pts.length < 2) return false;
                if (!w.__p) {
                    w.__p = 1;
                    var r = c.getBoundingClientRect();
                    c.dispatchEvent(new MouseEvent('click', { clientX: r.left + r.width / 2, clientY: r.top + 20, bubbles: true }));
                    return false;
                }
                return /picked sample/.test(document.body.innerText);
            })()" 30000 || die "dashboard broadcast: the chart did not draw or the click never picked"
        cdp_dom /processes 1280x800 "(function () {
                var w = window, s = sessionStorage;
                if (!w.wui || w.wui.status !== 'open') return false;
                if (!document.querySelector('tbody tr') || document.querySelector('canvas'))
                    return false;
                if (!s.__r) { s.__r = '1'; location.reload(); return false; }
                return document.querySelector('tbody tr') && !document.querySelector('canvas');
            })()" 30000 || die "dashboard broadcast: a tab did not keep its own route across a reload"
        stop_server
        echo "ok: dashboard broadcast in headless Chrome — kill dialog, chart pick, per-viewer route kept"

        # Capability elements in a real browser (examples/wui/capabilities.qml,
        # §9.12a): Clipboard reports granted on localhost, and both forms copy
        # from a real click (CDP_USER: focused page, clicks as user gestures) —
        # the click-bound one inside the button's click, the device one through
        # the push/reply round trip, inside the click's activation window.
        start_server ../../examples/wui/capabilities.qml 127.0.0.1:0 --web-root ../../examples/wui/web
        CDP_USER=1 cdp_dom / 900x760 "(function () {
                var w = window, t = document.body.innerText;
                var btn = function (s) {
                    return Array.prototype.filter.call(document.querySelectorAll('button'),
                        function (b) { return b.textContent.indexOf(s) >= 0; })[0];
                };
                if (!w.wui || w.wui.status !== 'open' || t.indexOf('permission granted · available') < 0) return false;
                if (!w.__c) { w.__c = 1; btn('click-bound').click(); return false; }
                if (w.__c === 1) {
                    if (!/click-bound: copied \d+ characters/.test(t)) return false;
                    w.__c = 2; btn('via device').click(); return false;
                }
                return /via device: copied \d+ characters/.test(t);
            })()" 30000 || die "capabilities: Clipboard did not copy in both forms"
        stop_server
        echo "ok: capability elements in headless Chrome — Clipboard granted, click-bound + device copy"

        # Client hooks in a real browser (examples/wui/hooks.qml): the "tail"
        # hook keeps an OVERFLOWING log at the bottom, and a click on the
        # "chart" hook's <canvas> comes back as the document's `picked` signal.
        start_server ../../examples/wui/hooks.qml 127.0.0.1:0 --web-root ../../examples/wui/web
        cdp_dom / 900x760 "(function () {
                var c = document.querySelector('canvas'), log = document.querySelector('.log');
                if (!c || !log) return false;
                if (!window.__clicked && log.children.length > 4) {
                    window.__clicked = 1;
                    var r = c.getBoundingClientRect();
                    c.dispatchEvent(new MouseEvent('click', { clientX: r.left + r.width / 2, clientY: r.top + 20, bubbles: true }));
                }
                return log.scrollHeight > log.clientHeight + 40
                    && log.scrollHeight - log.scrollTop - log.clientHeight < 24
                    && /picked sample/.test(document.body.innerText);
            })()" 30000 || die "hooks: the log did not follow, or the chart click never came back"
        # A reconnect keeps the page: the reader's scroll position in the log
        # and the hooked elements themselves (no remount) survive it.
        cdp_dom / 900x760 "(function () {
                var w = window, log = document.querySelector('.log'), c = document.querySelector('canvas');
                if (!log || !w.wui) return false;
                if (!w.__s) {
                    if (log.children.length < 20) return false;
                    w.__s = 1; w.__seen = [];
                    w.wui.on('status', function (s) { w.__seen.push(s); });
                    log.scrollTop = 40; log.dispatchEvent(new Event('scroll'));
                    w.__top = log.scrollTop; w.__log = log; w.__c = c; w.__n = log.children.length;
                    w.wui._ws.close();
                    return false;
                }
                return w.__seen.indexOf('open') >= 0 && w.wui.status === 'open'
                    && log === w.__log && c === w.__c && log.children.length > w.__n
                    && log.scrollTop === w.__top;
            })()" 30000 || die "hooks: a reconnect lost the log's scroll position or rebuilt the hooked nodes"
        stop_server
        echo "ok: client hooks (tail, chart emit) in headless Chrome; a reconnect keeps scroll + hooks"
    fi
fi

# --- 13. the client-script language floor ---------------------------------------
mkdir -p "$tmp/web"
printf 'Wui.hook("good", { mounted: function () {} });\n' >"$tmp/web/good.js"
printf 'Wui.hook("elem", { mounted: function () {} });\n' >"$tmp/web/element.js"
printf 'async function main() { await null; }\n' >"$tmp/web/bad.js"
start_server fixtures/wui-floor.qml 127.0.0.1:0 --web-root "$tmp/web"
check floor "FLOOR OK"
grep -q "client script 'bad.js' is outside the language floor" "$tmp/srv.log" \
    || die "no floor warning for bad.js"
grep -q "good.js' is outside" "$tmp/srv.log" && die "floor warning for the in-floor page script"
grep -q "element.js' is outside" "$tmp/srv.log" && die "floor warning for the in-floor element script"
stop_server
QOREJS_WUI_FLOOR=off start_server fixtures/wui-floor.qml 127.0.0.1:0 --web-root "$tmp/web"
check floor "FLOOR OK"
grep -q "outside the language floor" "$tmp/srv.log" && die "floor warning despite QOREJS_WUI_FLOOR=off"
stop_server
echo "ok: language floor — the out-of-floor script warned at load, in-floor ones silent, QOREJS_WUI_FLOOR=off silences"

# --- 14. the local Device back -------------------------------------------------
start_server fixtures/wui-device-app.qml 127.0.0.1:0 --device fixtures/devhome.qml
check devhome "DEVHOME OK"
stop_server
# One document and one device for every viewer: the shape for exclusive hardware.
start_server fixtures/wui-device-app.qml 127.0.0.1:0 --device fixtures/devhome.qml --broadcast
check devhome "DEVHOME OK"
stop_server
printf 'import QtQml\nQtObject { property int x: nope( }\n' >"$tmp/Broken.qml"
out=$(timeout 10 "$BIN" --serve-web fixtures/wui-device-app.qml 127.0.0.1:0 --device "$tmp/Broken.qml" 2>&1); rc=$?
[ "$rc" -ne 0 ] || die "a broken --device document did not fail startup"
printf '%s' "$out" | grep -q "could not load.*Broken.qml:2" || die "broken --device: no load error ($out)"
echo "ok: local Device back — state, calls, signals bridged in-process; a broken device fails fast"

# --- 15. a credential knob without a usable principal --------------------------
# "Is a login needed" follows from the number of credentials, so a typo that
# drops the only one would serve the app to everyone. It must not start.
echo '{ "ops": { "tokn": "s3cr3t" } }' >"$tmp/typo-acl.json"
for knob in "QOREJS_REMOTE_TOKENS=s3cr3t" "QOREJS_REMOTE_ACL=$tmp/typo-acl.json"; do
    for mode in "--serve-web $APP" "--serve-state fixtures/devhome.qml"; do
        out=$(env "$knob" timeout 10 "$BIN" $mode 127.0.0.1:0 2>&1); rc=$?
        [ "$rc" -eq 1 ] || die "$mode with $knob exited $rc, want 1 ($out)"
        printf '%s' "$out" | grep -q "no usable principal" || die "$mode with $knob: no reason given ($out)"
        printf '%s' "$out" | grep -q "waiting for" && die "$mode with $knob bound a port ($out)"
    done
done
echo "ok: a credential knob without a usable principal refuses to start"

echo "OK"
