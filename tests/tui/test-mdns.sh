#!/usr/bin/env bash
# mDNS / DNS-SD announcement (plans/wui-local-home.md §6, remote-shared.js
# announceMdns): the serve hosts register `_qorejs._tcp` with Avahi over the
# system D-Bus. Checked with avahi-browse against the live daemon:
#   1. --serve-state, QOREJS_MDNS=1 on loopback: announced with port + TXT;
#   2. default rule: a loopback bind is not announced, QOREJS_MDNS=0 never;
#   3. --serve-web announces mode=web;
#   4. two hosts with one name: the second is renamed by Avahi ("… #2").
# Needs avahi-daemon on the system bus and avahi-browse; SKIPs otherwise.
# Instance names carry the test's PID, so a parallel run or a real device on
# the LAN does not interfere.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"
command -v avahi-browse >/dev/null || { echo "SKIP: avahi-browse not installed"; exit 0; }
busctl --system status org.freedesktop.Avahi >/dev/null 2>&1 \
    || { echo "SKIP: no Avahi on the system bus"; exit 0; }

tmp=$(mktemp -d); pids=()
cleanup() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null; done; rm -rf "$tmp"; }
trap cleanup EXIT
die() { echo "FAIL: $*"; for f in "$tmp"/*.log; do echo "--- $f"; cat "$f"; done; exit 1; }

# start <log-name> <env...> -- <qorejs args...>; waits for the readiness line.
start() {
    local name=$1; shift
    local envs=()
    while [ "$1" != -- ]; do envs+=("$1"); shift; done; shift
    env "${envs[@]}" "$BIN" "$@" >"$tmp/$name.log" 2>&1 &
    pids+=($!)
    for _ in $(seq 1 100); do grep -q '^serving ' "$tmp/$name.log" && return 0; sleep 0.05; done
    die "$name never served"
}
# browse <instance-substring> <timeout-s>: resolved avahi-browse lines for it.
# avahi-browse -p escapes a space as \032 and '#' as \035.
browse() {
    local want=${1// /\\032}
    want=${want//#/\\035}
    for _ in $(seq 1 "$2"); do
        timeout 3 avahi-browse -prt _qorejs._tcp 2>/dev/null | grep '^=' | grep -F "$want" && return 0
        sleep 0.5
    done
    return 1
}
# wait_log <log-name> <pattern>
wait_log() {
    for _ in $(seq 1 100); do grep -q "$2" "$tmp/$1.log" && return 0; sleep 0.05; done
    die "$1: never logged '$2'"
}

tag="qorejs-test-$$"

# --- 1. announced, with port and TXT ------------------------------------------
start s1 QOREJS_MDNS=1 QOREJS_MDNS_NAME="$tag-state" -- --serve-state "$DEVICE" 127.0.0.1:0
port=$(sed -n 's/^serving .* on 127\.0\.0\.1:\([0-9]*\) .*/\1/p' "$tmp/s1.log")
wait_log s1 "mDNS: announced \"$tag-state\""
line=$(browse "$tag-state" 10) || die "avahi-browse never saw $tag-state"
[[ "$line" == *";$port;"* ]] || die "port $port missing: $line"
[[ "$line" == *'"mode=state"'* && "$line" == *'"scheme=ws"'* ]] || die "TXT: $line"
echo "ok: --serve-state announced _qorejs._tcp (port, mode=state, scheme=ws)"

# --- 2. default rule ------------------------------------------------------------
start s2 QOREJS_MDNS_NAME="$tag-loop" -- --serve-state "$DEVICE" 127.0.0.1:0
start s3 QOREJS_MDNS=0 QOREJS_MDNS_NAME="$tag-off" -- --serve-state "$DEVICE" 127.0.0.1:0
sleep 1
grep -q 'mDNS' "$tmp/s2.log" && die "a loopback bind tried to announce"
grep -q 'mDNS' "$tmp/s3.log" && die "QOREJS_MDNS=0 tried to announce"
browse "$tag-loop" 2 >/dev/null && die "loopback bind announced"
browse "$tag-off" 2 >/dev/null && die "QOREJS_MDNS=0 announced"
echo "ok: not announced for a loopback bind (default) nor with QOREJS_MDNS=0"

# --- 3. --serve-web -------------------------------------------------------------
start w1 QOREJS_MDNS=1 QOREJS_MDNS_NAME="$tag-web" -- --serve-web ../../examples/wui/todo.qml 127.0.0.1:0
wait_log w1 "mDNS: announced \"$tag-web\""
line=$(browse "$tag-web" 10) || die "avahi-browse never saw $tag-web"
[[ "$line" == *'"mode=web"'* ]] || die "TXT: $line"
echo "ok: --serve-web announced mode=web"

# --- 4. collision -----------------------------------------------------------------
start c1 QOREJS_MDNS=1 QOREJS_MDNS_NAME="$tag-dup" -- --serve-state "$DEVICE" 127.0.0.1:0
wait_log c1 "mDNS: announced \"$tag-dup\""
start c2 QOREJS_MDNS=1 QOREJS_MDNS_NAME="$tag-dup" -- --serve-state "$DEVICE" 127.0.0.1:0
wait_log c2 "mDNS: \"$tag-dup\" is taken, trying"
wait_log c2 "mDNS: announced \"$tag-dup #2\""
browse "$tag-dup #2" 10 >/dev/null || die "renamed instance not browsable"
echo "ok: a name collision is renamed by Avahi and announced"
echo "PASS"
