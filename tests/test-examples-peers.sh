#!/usr/bin/env bash
# requires: network httpserver sql serial lognet
# The examples that need somebody at the other end: a server, a peer, a signal, a file.
# (plans/030-global-review.md, R14-13; the others are in test-examples.js and
# test-examples-qml.js)
set -u
cd "$(dirname "$0")/../examples"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
tmp=$(mktemp -d); trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$tmp"' EXIT
export TMPDIR="$tmp"

mkfifo "$tmp/hold"
python3 ../tests/helpers/example-peers.py <"$tmp/hold" >"$tmp/ports" 2>"$tmp/heard" &
exec 8>"$tmp/hold"
for _ in $(seq 100); do [ -s "$tmp/ports" ] && break; sleep 0.05; done
read -r web echo log <"$tmp/ports" || { echo "FAIL: no peers"; exit 1; }

# run <name> <text it has to print> <example> [args...]
run() {
    local name=$1 want=$2 code=0; shift 2
    timeout 20 "$BIN" "$@" >"$tmp/$name" 2>&1 8>&- || code=$?
    { [ $code = 0 ] && grep -qF -- "$want" "$tmp/$name"; } && return
    { echo "FAIL: $*: exit code $code, wanted '$want':"; cat "$tmp/$name"; } >"$tmp/$name.fail"
}
# daemon <name> <what it prints when ready> <text at the end> <command to run then> <example> [args...]
daemon() {
    local name=$1 ready=$2 want=$3 then=$4 pid; shift 4
    timeout 20 "$BIN" "$@" >"$tmp/$name" 2>&1 8>&- & pid=$!
    for _ in $(seq 100); do grep -qF "$ready" "$tmp/$name" && break; sleep 0.05; done
    child=$(pgrep -P $pid) eval "$then"
    wait $pid && grep -qF -- "$want" "$tmp/$name" && return
    { echo "FAIL: $*: wanted '$want':"; cat "$tmp/$name"; } >"$tmp/$name.fail"
}

ln -s . "$tmp/loop"
printf 'a,b\n1,x\n2,y\n' >"$tmp/in.csv"
free=$(python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
jobs=()
bg() { "$@" & jobs+=($!); }
bg run get "page" http-get.js "http://127.0.0.1:$web/"
bg run post 'got {"a":1}' http-post.js "http://127.0.0.1:$web/" '{"a":1}'
bg run echo "echo: " tcp-echo-client.js 127.0.0.1 "$echo"
bg run scan "1 open port(s): $web" port-scan.js --start "$web" --end "$web" 127.0.0.1
bg run syslog "RFC 5424" log-syslog-forward.js 127.0.0.1 "$log"
bg run server "GET /users/7 -> 200" http-server.js
bg run websocket "client: closed" http-websocket.js
bg run csv "imported 2 rows into data" csv-to-sqlite.js "$tmp/in.csv" "$tmp/csv.db"
bg run persist "a line" sqlite-persist.js "a line"
bg run find "1 files" find.js "$tmp" "in.csv"
# On a bus of its own: nobody wants a notification on the desktop for each test.
notify() {
    local code=0
    timeout 20 dbus-run-session -- python3 ../tests/helpers/fake-notifications.py \
        "$BIN" dbus-notify.js "Disk full" "on /var" critical >"$tmp/notify" 2>&1 8>&- || code=$?
    [ "$code $(sort "$tmp/notify")" = "0 Disk full on /var Byte 2 Struct True
notification 7" ] || { echo "FAIL: dbus-notify.js: exit code $code"; cat "$tmp/notify"; } >"$tmp/notify.fail"
}
[ -d "$(dirname "$BIN")/qml/Qore/DBus" ] && command -v dbus-run-session >/dev/null \
    && python3 -c 'import dbus, gi' 2>/dev/null && bg notify
command -v socat >/dev/null && bg run serial "loopback received" serial-loopback.js
bg daemon udp "listening" "] hello" \
    "printf hello >/dev/udp/127.0.0.1/$free; sleep 0.3; kill -TERM \$child" udp-logger.js "$free"
bg daemon signal "send SIGTERM" "received SIGINT" 'kill -INT $child' signal-handler.js
bg daemon sighup "daemon running" "after 2 load(s)" 'kill -HUP $child; sleep 0.3; kill -TERM $child' \
    reload-on-sighup.js
bg daemon tail "broadcasting" "broadcasting" \
    "exec 7<>/dev/tcp/127.0.0.1/$((free + 1)); read -r -t 5 line <&7; [[ \$line ]] && kill -TERM \$child" \
    log-net-tail.js "$((free + 1))"
wait "${jobs[@]}"
run repl "3	x" sqlite-repl.js < <(printf 'create table t(a, b);\ninsert into t values (3, "x");\nselect * from t;\n')
run cached-1 "page" http-cache.js "http://127.0.0.1:$web/" "$tmp/cache.db"
[ -s "$tmp/heard" ] || echo "FAIL: log-syslog-forward.js: nothing arrived" >"$tmp/heard.fail"

cat "$tmp"/*.fail 2>/dev/null && exit 1
echo "PASS: test-examples-peers"
