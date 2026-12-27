#!/usr/bin/env bash
# requires: httpserver network
# `--serve-web` behind a web server (plans/033-wui-web-app.md §5.1): QOREJS_PUBLIC_URL and
# QOREJS_TRUSTED_PROXY. The web server is fixtures/web-proxy.js; the visitors are curl on
# 127.0.0.2 and up, so each really has an address of its own.
#
#   1. six visitors at once all get the rendered page (without the setting they
#      share one address, and with it the limit of 4 renders);
#   2. an address the visitor claims for itself is not believed, nor is the header
#      of a peer that is not the proxy;
#   3. the public origin may open the WebSocket, a foreign one may not;
#   4. https outside: cookies are `Secure`, the start message shows the public address;
#   5. settings that cannot work end the start.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
APP="../../examples/wui/hello.qml"
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }
curl -s --interface 127.0.0.2 -m 1 http://127.0.0.1:1/ ; [ $? = 45 ] && { echo "SKIP: only one loopback address"; exit 0; }

tmp=$(mktemp -d)
srv_pid=""; proxy_pid=""
stop() {
    [ -n "$proxy_pid" ] && kill "$proxy_pid" 2>/dev/null
    [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null
    wait 2>/dev/null
    proxy_pid=""; srv_pid=""
}
trap 'stop; rm -rf "$tmp"' EXIT
die() { echo "FAIL: $*"; sed 's/^/  srv| /' "$tmp/srv.log"; exit 1; }

# wait_port <file> <sed expression> <pid> — prints the port the program announced.
wait_port() {
    local p
    for _ in $(seq 1 200); do
        p=$(sed -n "$2" "$1" | head -1)
        [ -n "$p" ] && { echo "$p"; return 0; }
        kill -0 "$3" 2>/dev/null || return 1
        sleep 0.05
    done
    return 1
}
# start [VAR=value...] — host and proxy; sets $port (the proxy's) and $direct (the host's).
start() {
    env QOREJS_QR=0 QOREJS_PUBLIC_URL=https://app.example.com "$@" \
        "$BIN" --serve-web "$APP" 127.0.0.1:0 >"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    direct=$(wait_port "$tmp/srv.log" 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_pid") || die "no host"
    "$BIN" fixtures/web-proxy.js "$direct" >"$tmp/proxy.log" 2>&1 &
    proxy_pid=$!
    port=$(wait_port "$tmp/proxy.log" 's/^proxy on \([0-9]\+\)$/\1/p' "$proxy_pid") || die "no proxy"
}
# page <port> <from> [curl options] — "full" for a rendered page, "empty" for the shell.
page() {
    local to=$1 from=$2; shift 2
    curl -s -m 10 --interface "$from" -H 'Host: app.example.com' -H 'Sec-Fetch-Mode: navigate' "$@" \
        "http://127.0.0.1:$to/" >"$tmp/page" || die "no answer for $from"
    grep -q '<h1[^>]*>.*Hello, world' "$tmp/page" && echo full || echo empty
}
upgrade() {   # upgrade <origin> <from>
    curl -s -m 2 -o /dev/null -w '%{http_code}' --interface "$2" -H 'Host: app.example.com' \
        -H "Origin: $1" -H 'Connection: Upgrade' -H 'Upgrade: websocket' -H 'Sec-WebSocket-Version: 13' \
        -H 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==' "http://127.0.0.1:$port/wui"
}

# --- 1. a render for everybody
start QOREJS_TRUSTED_PROXY=127.0.0.1
for i in 2 3 4 5 6 7; do
    [ "$(page "$port" 127.0.0.$i)" = full ] || die "visitor 127.0.0.$i got the empty page"
done
grep -q 'TRUSTED_PROXY' "$tmp/srv.log" && die "warns although the proxy is named"
stop

# --- 2. who is believed
start QOREJS_TRUSTED_PROXY=127.0.0.1
for i in 1 2 3 4; do
    [ "$(page "$port" 127.0.0.8 -H "X-Forwarded-For: 10.0.0.$i")" = full ] || die "render $i of one visitor"
done
[ "$(page "$port" 127.0.0.8 -H 'X-Forwarded-For: 10.0.0.5')" = empty ] ||
    die "a visitor got around the limit with an address of its own choice"
[ "$(page "$port" 127.0.0.9)" = full ] || die "the limit of one visitor hit another"
stop
start QOREJS_TRUSTED_PROXY=127.0.0.1
for i in 1 2 3 4; do
    [ "$(page "$direct" 127.0.0.8 -H "X-Forwarded-For: 10.0.0.$i")" = full ] || die "render $i of one visitor"
done
[ "$(page "$direct" 127.0.0.8 -H 'X-Forwarded-For: 10.0.0.5')" = empty ] ||
    die "the header of a peer that is not the proxy was believed"

# --- 3. the WebSocket
code=$(upgrade https://app.example.com 127.0.0.9)
[ "$code" = 101 ] || die "the public origin was answered with $code"
grep -q 'connected from 127\.0\.0\.9 ' "$tmp/srv.log" || die "the log does not name the visitor"
code=$(upgrade https://evil.example.com 127.0.0.9) || die "a refusal does not end"
[ "$code" = 403 ] || die "a foreign origin was answered with $code"
stop

# --- 4. https outside
start QOREJS_REMOTE_TOKEN=s3cret
grep -q '^web: https://app\.example\.com/ (login required)' "$tmp/srv.log" || die "wrong address at the start"
grep -q 'QOREJS_TRUSTED_PROXY is not set' "$tmp/srv.log" || die "no word about the missing setting"
grep -q 'plain http' "$tmp/srv.log" && die "warns about plain http behind https"
curl -s -m 10 -D "$tmp/head" -o /dev/null -H 'Host: app.example.com' -H 'Origin: https://app.example.com' \
    -d '{"token":"s3cret"}' "http://127.0.0.1:$port/_qore/login"
grep -qi '^set-cookie: qore_session_.*; Secure' "$tmp/head" || die "the login cookie is not Secure: $(cat "$tmp/head")"
curl -s -m 10 -D "$tmp/head" -o /dev/null -H 'Host: app.example.com' -H "Cookie: wui_resume_$direct=x" "http://127.0.0.1:$port/"
grep -qi '^set-cookie: wui_resume_.*; Secure' "$tmp/head" || die "the resume cookie is not Secure: $(cat "$tmp/head")"
stop
start QOREJS_PUBLIC_URL=http://app.example.com QOREJS_REMOTE_TOKEN=s3cret
curl -s -m 10 -D "$tmp/head" -o /dev/null -H 'Host: app.example.com' -d '{"token":"s3cret"}' "http://127.0.0.1:$port/_qore/login"
grep -qi '^set-cookie: qore_session_' "$tmp/head" || die "no login over http"
grep -qi '^set-cookie: .*; Secure' "$tmp/head" && die "a Secure cookie for an http address"
grep -q 'plain http' "$tmp/srv.log" || die "no warning about a login over plain http"
stop

# --- 5. what cannot work
refused() {   # refused <text> VAR=value
    env "$2" timeout 10 "$BIN" "${MODE:---serve-web}" "${DOC:-$APP}" 127.0.0.1:0 >"$tmp/srv.log" 2>&1
    [ $? = 1 ] || die "started with $2"
    grep -q "$1" "$tmp/srv.log" || die "does not say why: $2"
}
refused 'has a path (/tickets/)' QOREJS_PUBLIC_URL=https://example.com/tickets/
refused 'not an http(s) address' QOREJS_PUBLIC_URL=app.example.com
refused 'takes IP addresses, not "localhost"' QOREJS_TRUSTED_PROXY=localhost
MODE=--serve-state DOC=../../examples/device/device.qml refused 'not an http(s) address' QOREJS_PUBLIC_URL=x

echo "OK"
