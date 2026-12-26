#!/usr/bin/env bash
# requires: httpserver
# The hosts that generate a QML module keep it in memory: killed, however hard,
# they leave nothing in the temp directory, and nothing of it reaches Qt's QML
# disk cache (plans/030-global-review.md, R1-15).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../../build/qorejs}")"
DEVICE="$(realpath ../../examples/device/device.qml)"
tmp=$(mktemp -d)
pids=()
cleanup() { [ ${#pids[@]} -gt 0 ] && kill -9 "${pids[@]}" 2>/dev/null; rm -rf "$tmp"; }
trap cleanup EXIT
fail=0
bad() { echo "FAIL: $*"; fail=1; }
await() {   # await <file> <text>
    for _ in $(seq 200); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.05; done
    bad "no '$2' in $1: $(cat "$1")"; return 1
}
port() { sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$1" | head -1; }

cat >"$tmp/state.qml" <<'QML'
import QtQml
import Device
QtObject {
    property SystemInfo dev: SystemInfo {}
    property Timer t: Timer { interval: 50; running: true; repeat: true
        onTriggered: if (dev.model) { console.log("UP " + dev.model); stop() } }
}
QML
cat >"$tmp/web.qml" <<'QML'
import Wui
import Device
Page { title: "t"; SystemInfo { id: dev } Text { text: "MODEL[" + dev.model + "]" } }
QML

# Every host gets a temp and a cache directory of its own to look at.
start() {   # start <name> <arguments...>
    local name="$1"; shift
    mkdir -p "$tmp/$name/tmp" "$tmp/$name/cache"
    TMPDIR="$tmp/$name/tmp" XDG_CACHE_HOME="$tmp/$name/cache" \
        stdbuf -oL "$BIN" "$@" >"$tmp/$name/log" 2>&1 &
    pids+=($!)
}

start device --serve-state "$DEVICE" 127.0.0.1:0
await "$tmp/device/log" 'on 127.0.0.1:' || exit 1
dev="127.0.0.1:$(port "$tmp/device/log")"
QOREJS_SERVE_SOURCE="$tmp/state.qml" start source --serve-state "$DEVICE" 127.0.0.1:0
await "$tmp/source/log" 'on 127.0.0.1:' || exit 1

start state-TERM --remote-state "$dev" "$tmp/state.qml"
start state-KILL --remote-state "$dev" "$tmp/state.qml"
start sourced-TERM --remote-state "127.0.0.1:$(port "$tmp/source/log")"
start web-INT --serve-web "$tmp/web.qml" 127.0.0.1:0 --device "$DEVICE"
for n in state-TERM state-KILL sourced-TERM; do await "$tmp/$n/log" 'UP '; done
if await "$tmp/web-INT/log" 'on 127.0.0.1:'; then
    page=$(curl -s -H 'Accept: text/html' "http://127.0.0.1:$(port "$tmp/web-INT/log")/")
    grep -q 'MODEL\[..*\]' <<<"$page" || bad "--serve-web --device: no model in the page: $page"
fi

i=2
for n in state-TERM state-KILL sourced-TERM web-INT; do
    [ -z "$(ls -A "$tmp/$n/tmp")" ] || bad "$n: files in the temp directory: $(find "$tmp/$n/tmp" | head -5)"
    # (Background jobs of a script ignore SIGINT; TERM stands in for it.)
    sig=${n#*-}; [ "$sig" = INT ] && sig=TERM
    kill -"$sig" "${pids[$i]}"; wait "${pids[$i]}" 2>/dev/null
    [ -z "$(ls -A "$tmp/$n/tmp")" ] || bad "$n: left behind: $(ls -A "$tmp/$n/tmp")"
    i=$((i+1))
done
# A second start adds nothing to the cache: no file in it has a new name.
before=$(find "$tmp/state-TERM/cache" -type f | sort)
start state-TERM --remote-state "$dev" "$tmp/state.qml"
await "$tmp/state-TERM/log" 'UP '; sleep 0.3
after=$(find "$tmp/state-TERM/cache" -type f | sort)
[ "$before" = "$after" ] || bad "the QML cache grows with every start: $(diff <(echo "$before") <(echo "$after"))"

[ $fail = 0 ] && echo "ok: hosts leave nothing behind"
exit $fail
