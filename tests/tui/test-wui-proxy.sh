#!/usr/bin/env bash
# requires: httpserver network
# `--serve-web` behind a web server (plans/033-wui-web-app.md §5.1, §5.4): QOREJS_PUBLIC_URL,
# QOREJS_TRUSTED_PROXY and QOREJS_PROXY_USER_HEADER. The web server is fixtures/web-proxy.js; the visitors are curl on
# 127.0.0.2 and up, so each really has an address of its own.
#
#   1. six visitors at once all get the rendered page (without the setting they
#      share one address, and with it the limit of 4 renders);
#   2. an address the visitor claims for itself is not believed, nor is the header
#      of a peer that is not the proxy;
#   3. the public origin may open the WebSocket, a foreign one may not;
#   4. https outside: cookies are `Secure`, the start message shows the public address;
#   5. the web server's login names the user; without a name, with one the visitor made
#      up, from another peer or a foreign origin there is no way in;
#   6. settings that cannot work end the start.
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
# LOGIN: more arguments for the proxy.
LOGIN=()
start() {
    : >"$tmp/srv.log"
    env QOREJS_QR=0 QOREJS_PUBLIC_URL=https://app.example.com "$@" \
        "$BIN" --serve-web "$APP" 127.0.0.1:0 >>"$tmp/srv.log" 2>&1 &
    srv_pid=$!
    direct=$(wait_port "$tmp/srv.log" 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_pid") || die "no host"
    "$BIN" fixtures/web-proxy.js "$direct" "${LOGIN[@]}" >"$tmp/proxy.log" 2>&1 &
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
upgrade() {   # upgrade <origin> <from> [curl options]
    local origin=$1 from=$2; shift 2
    curl -s -m 2 -o /dev/null -w '%{http_code}' --interface "$from" -H 'Host: app.example.com' "$@" \
        ${origin:+-H "Origin: $origin"} -H 'Connection: Upgrade' -H 'Upgrade: websocket' -H 'Sec-WebSocket-Version: 13' \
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

# --- 5. the web server's login
ask() {       # ask <port> <from> <path> [curl options]: sets $code, the answer is in $tmp/body
    local to=$1 from=$2 path=$3; shift 3
    code=$(curl -s -m 10 -o "$tmp/body" -w '%{http_code}' --interface "$from" -H 'Host: app.example.com' \
        -H 'Sec-Fetch-Mode: navigate' "$@" "http://127.0.0.1:$to$path")
}
in_as() {     # in_as <from> <user> [curl options]: the page, the session and the WebSocket agree
    local from=$1 user=$2; shift 2
    ask "$port" "$from" / "$@"
    [ "$code" = 200 ] && grep -qF "you are $user<" "$tmp/body" || die "page for $user: $code"
    grep -q '"login":"proxy"' "$tmp/body" || die "the page does not know who does the login"
    ask "$port" "$from" /_qore/session "$@"
    [ "$code" = 200 ] && grep -qF "{\"auth\":\"proxy\",\"principal\":\"$user\"}" "$tmp/body" || die "session of $user: $code $(cat "$tmp/body")"
    code=$(upgrade https://app.example.com "$from" "$@")
    [ "$code" = 101 ] || die "WebSocket of $user: $code"
    grep -qF "connected from $from as $user " "$tmp/srv.log" || die "the log does not name $user"
}
kept_out() {  # kept_out <port> <from> <why, in the log> [curl options]
    local to=$1 from=$2 why=$3; shift 3
    : >"$tmp/srv.log"
    ask "$to" "$from" / "$@"
    [ "$code" = 403 ] || die "page, $why: $code"
    grep -q 'Hello' "$tmp/body" && die "the document is in a refused page"
    ask "$to" "$from" /_qore/session "$@"
    [ "$code" = 401 ] && grep -q '^{"auth":"proxy"}$' "$tmp/body" || die "session, $why: $code"
    code=$(port=$to upgrade https://app.example.com "$from" "$@")
    [ "$code" = 401 ] || die "WebSocket, $why: $code"
    [ "$(grep -c "refused: .*$why" "$tmp/srv.log")" = 1 ] && [ "$(grep -c "refused upgrade: .*$why" "$tmp/srv.log")" = 1 ] ||
        die "the log does not say: $why"
}
USERS=(127.0.0.2=alice "127.0.0.3=Jürgen Groß" "127.0.0.4=(null)" 127.0.0.5=)
BY_PROXY=(QOREJS_TRUSTED_PROXY=127.0.0.1 QOREJS_PROXY_USER_HEADER=X-Remote-User)
LOGIN=(set X-Remote-User "${USERS[@]}")
start "${BY_PROXY[@]}"
grep -q '^web: https://app\.example\.com/ (login by the web server: X-Remote-User)' "$tmp/srv.log" || die "the start does not name the login"
in_as 127.0.0.2 alice
in_as 127.0.0.3 'Jürgen Groß'
in_as 127.0.0.2 alice -H 'X-Remote-User: admin' -H 'x-remote-user: root'
code=$(upgrade https://evil.example.com 127.0.0.2)
[ "$code" = 403 ] || die "a foreign page got in with alice's login: $code"
code=$(upgrade '' 127.0.0.2)
[ "$code" = 403 ] || die "a WebSocket without an origin: $code"
ask "$port" 127.0.0.2 /_qore/login -d '{"token":"x"}'
[ "$code" = 404 ] || die "a second login: $code"
kept_out "$port" 127.0.0.9 'no X-Remote-User'
kept_out "$port" 127.0.0.9 'no X-Remote-User' -H 'X-Remote-User: alice'
kept_out "$port" 127.0.0.4 'no X-Remote-User'
kept_out "$port" 127.0.0.5 'no X-Remote-User'
kept_out "$direct" 127.0.0.2 '127\.0\.0\.2 is not on QOREJS_TRUSTED_PROXY' -H 'X-Remote-User: alice'
kept_out "$direct" 127.0.0.2 '127\.0\.0\.2 is not on QOREJS_TRUSTED_PROXY' -H 'X-Remote-User: alice' -H 'X-Forwarded-For: 127.0.0.1'
stop

# A web server that adds its header beside the visitor's own: nobody gets another name.
LOGIN=(add X-Remote-User "${USERS[@]}")
start "${BY_PROXY[@]}"
in_as 127.0.0.2 alice
kept_out "$port" 127.0.0.2 'came twice' -H 'X-Remote-User: admin'
kept_out "$port" 127.0.0.2 'came twice' -H 'x-remote-user: admin'
stop

# The name belongs to the instance: another user does not get it, whatever the cookie says.
LOGIN=(set X-Remote-User 127.0.0.2=alice 127.0.0.3=bob)
start "${BY_PROXY[@]}"
ask "$port" 127.0.0.2 /
id=$(sed -n 's/.*"session":"\([0-9a-f]*\)".*/\1/p' "$tmp/body")
[ -n "$id" ] || die "no instance in the page"
ask "$port" 127.0.0.3 / -H "Cookie: wui_resume_$direct=$id"
grep -q 'you are bob<' "$tmp/body" && ! grep -q "$id" "$tmp/body" || die "bob got alice's instance"
ask "$port" 127.0.0.2 / -H "Cookie: wui_resume_$direct=$id"
grep -q "$id" "$tmp/body" || die "alice does not get her own back"
stop
LOGIN=()

# --- 6. what cannot work
refused() {   # refused <text> VAR=value...
    local why=$1; shift
    env "$@" timeout 10 "$BIN" "${MODE:---serve-web}" "${DOC:-$APP}" 127.0.0.1:0 >"$tmp/srv.log" 2>&1
    [ $? = 1 ] || die "started with $*"
    grep -q "$why" "$tmp/srv.log" || die "does not say why: $*"
}
refused 'needs QOREJS_TRUSTED_PROXY' QOREJS_PROXY_USER_HEADER=X-Remote-User
refused 'not the name of a header' QOREJS_TRUSTED_PROXY=127.0.0.1 'QOREJS_PROXY_USER_HEADER=X-Remote-User: bob'
refused 'exclude each other' "${BY_PROXY[@]}" QOREJS_REMOTE_TOKEN=s3cret
refused 'exclude each other' "${BY_PROXY[@]}" QOREJS_REMOTE_TOKENS=ops:s3cret
MODE=--serve-state DOC=../../examples/device/device.qml refused 'works with --serve-web only' "${BY_PROXY[@]}"
refused 'has a path (/tickets/)' QOREJS_PUBLIC_URL=https://example.com/tickets/
refused 'not an http(s) address' QOREJS_PUBLIC_URL=app.example.com
refused 'takes IP addresses, not "localhost"' QOREJS_TRUSTED_PROXY=localhost
MODE=--serve-state DOC=../../examples/device/device.qml refused 'not an http(s) address' QOREJS_PUBLIC_URL=x

echo "OK"
