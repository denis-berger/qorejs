#!/usr/bin/env bash
# mDNS announcement follows Avahi coming and going (remote-shared.js
# announceMdns, plans/wui-local-home.md §6), checked against fake-avahi.py on
# a private bus handed to qorejs as its system bus:
#   1. Avahi starting AFTER the host (boot order): announced once it appears;
#   2. Avahi restarting: announced again on the new instance (which reuses
#      the old group path — the old generation's relay must stay quiet);
#   3. a host-name change (Server state 1 then 2): reset, then re-added;
#   4. Avahi still "registering" at announce time: added once running;
#   5. a specific bind is scoped to its interface and address family.
# Needs dbus-daemon and python3 with dbus + gi; SKIPs otherwise.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
DEVICE="../../examples/device/device.qml"
command -v dbus-daemon >/dev/null || { echo "SKIP: dbus-daemon not installed"; exit 0; }
python3 -c "import dbus, dbus.service; from gi.repository import GLib" 2>/dev/null \
    || { echo "SKIP: python3 dbus/gi not available"; exit 0; }

tmp=$(mktemp -d); pids=(); fake=""
cleanup() {
    for p in "${pids[@]}" $fake; do kill "$p" 2>/dev/null; done
    [ -n "${bus_pid:-}" ] && kill "$bus_pid" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT
die() { echo "FAIL: $*"; for f in "$tmp"/*.log; do echo "--- $f"; cat "$f"; done; exit 1; }

read -r addr bus_pid < <(dbus-daemon --session --fork --print-address=1 --print-pid=1 | paste -s -d' ')
[ -n "$addr" ] || die "no private bus"

# fake_up [env...]: start fake-avahi.py, wait until it owns the name.
fake_up() {
    env "$@" DBUS_SESSION_BUS_ADDRESS="$addr" python3 fake-avahi.py "$tmp/avahi.log" &
    fake=$!
    for _ in $(seq 1 100); do grep -q '^up' "$tmp/avahi.log" 2>/dev/null && return 0; sleep 0.05; done
    die "fake avahi never came up"
}
fake_down() { kill "$fake"; wait "$fake" 2>/dev/null; fake=""; }
start() {
    local name=$1; shift
    DBUS_SYSTEM_BUS_ADDRESS="$addr" QOREJS_MDNS=1 QOREJS_MDNS_NAME=t "$BIN" "$@" \
        >"$tmp/$name.log" 2>&1 &
    pids+=($!)
    for _ in $(seq 1 100); do grep -q '^serving ' "$tmp/$name.log" && return 0; sleep 0.05; done
    die "$name never served"
}
# wait_count <file> <pattern> <n>: until <pattern> matches n lines.
wait_count() {
    for _ in $(seq 1 100); do
        [ "$(grep -c "$2" "$1" 2>/dev/null)" -ge "$3" ] && return 0; sleep 0.05
    done
    die "$1: '$2' never reached $3"
}
stop_all() { for p in "${pids[@]}"; do kill "$p" 2>/dev/null; wait "$p" 2>/dev/null; done; pids=(); }

# --- 1. Avahi after the host ----------------------------------------------------
start h1 --serve-state "$DEVICE" 0.0.0.0:0
grep -q 'will announce when it starts' "$tmp/h1.log" || die "no 'will announce' line"
fake_up
wait_count "$tmp/avahi.log" '^add -1 -1 t ' 1
wait_count "$tmp/h1.log" 'mDNS: announced "t"' 1
echo "ok: Avahi started after the host — announced once it appeared"

# --- 2. restart ----------------------------------------------------------------------
fake_down
wait_count "$tmp/h1.log" 'mDNS: Avahi stopped' 1
fake_up
wait_count "$tmp/avahi.log" '^add -1 -1 t ' 2
wait_count "$tmp/h1.log" 'mDNS: announced "t"' 2
sleep 0.5
[ "$(grep -c '^add' "$tmp/avahi.log")" -eq 2 ] || die "restart added more than once"
echo "ok: Avahi restart — announced again, once"

# --- 3. host-name change -----------------------------------------------------------
kill -USR1 "$fake"
wait_count "$tmp/avahi.log" '^reset' 1
wait_count "$tmp/avahi.log" '^add -1 -1 t ' 3
grep -A99 '^reset' "$tmp/avahi.log" | grep -q '^add' || die "add did not follow reset"
echo "ok: Avahi host-name change — reset, re-added once running"
stop_all; fake_down; : >"$tmp/avahi.log"

# --- 4. registering at announce time -----------------------------------------------
fake_up FAKE_AVAHI_STATE=1
start h4 --serve-state "$DEVICE" 0.0.0.0:0
sleep 0.5
grep -q '^add' "$tmp/avahi.log" && die "added while Avahi was registering"
wait_count "$tmp/avahi.log" '^add -1 -1 t ' 1
echo "ok: Avahi registering at announce time — added once running"
stop_all; : >"$tmp/avahi.log"

# --- 5. specific bind ----------------------------------------------------------------
read -r ifname ip < <(ip -o -4 addr show scope global 2>/dev/null | awk '{split($4,a,"/"); print $2, a[1]; exit}')
if [ -z "${ip:-}" ]; then
    echo "skip: no global IPv4 address for the specific-bind case"
else
    idx=$(cat "/sys/class/net/$ifname/ifindex")
    start h5 --serve-state "$DEVICE" "$ip:0"
    wait_count "$tmp/avahi.log" "^add $idx 0 t " 1
    wait_count "$tmp/h5.log" "mDNS: announced \"t\" as _qorejs._tcp on $ifname" 1
    echo "ok: bound to $ip — announced on $ifname (index $idx), IPv4 only"
fi
echo "PASS"
