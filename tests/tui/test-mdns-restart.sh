#!/usr/bin/env bash
# requires: network dbus httpserver
# mDNS announcement follows Avahi coming and going (remote-shared.js
# announceMdns, plans/027-wui-local-home.md §6), checked against fake-avahi.py on
# a private bus handed to qorejs as its system bus:
#   1. Avahi starting AFTER the host (boot order): announced once it appears;
#   2. Avahi restarting: announced again on the new instance (which reuses
#      the old group path — the old generation's relay must stay quiet);
#   3. a host-name change (Server state 1 then 2): reset, then re-added;
#   4. Avahi still "registering" at announce time: added once running;
#   5. a specific bind is scoped to its interface and address family;
#   6. the gate trusts the host name Avahi ANSWERS for (a conflict rename),
#      not only the device's own;
#   7. the client side: an announcement cannot talk a client that expects TLS
#      (QOREJS_TLS_CA / _INSECURE) into plain ws or tcp (review finding R1-5).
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
stop_all; fake_down; : >"$tmp/avahi.log"

# --- 6. the gate: Avahi's host name is the device's own ------------------------------
# Avahi renamed this host (a name conflict on the LAN): a page it serves at
# the new name is its own page. The D-Bus call is asynchronous, so poll.
own="$(hostname | cut -d. -f1 | tr '[:upper:]' '[:lower:]').local"
renamed="${own%.local}-2.local"
fake_up FAKE_AVAHI_HOSTNAME="$renamed"
start h6 --serve-state "$DEVICE" 0.0.0.0:0
port=$(sed -n 's/^serving .* on 0\.0\.0\.0:\([0-9]*\) .*/\1/p' "$tmp/h6.log")
[ -n "$port" ] || die "no port in h6.log"
upgrade_code() {   # <host header> <origin> — prints the upgrade's HTTP status
    curl -s -o /dev/null -m 2 -w '%{http_code}' \
         -H "Host: $1" -H "Origin: $2" -H 'Connection: Upgrade' -H 'Upgrade: websocket' \
         -H 'Sec-WebSocket-Version: 13' -H 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==' \
         "http://127.0.0.1:$port/device"
}
c=""
for _ in $(seq 1 40); do
    c=$(upgrade_code "$renamed:$port" "http://$renamed:$port")
    [ "$c" = 101 ] && break
    sleep 0.1
done
[ "$c" = 101 ] || die "Avahi's host name $renamed refused ($c)"
c=$(upgrade_code "${renamed%.local}-3.local:$port" "http://${renamed%.local}-3.local:$port")
[ "$c" = 403 ] || die "a .local name that is neither the device's nor Avahi's accepted ($c)"
echo "ok: the host name Avahi answers for counts as the device's own page"
# A host name Avahi reports under another domain is not a link-multicast
# name: ignored. Avahi stopping (and starting again) makes the host re-ask,
# so the renamed name is forgotten with it.
fake_down
fake_up FAKE_AVAHI_HOSTNAME="${own%.local}.lan."
c=""
for _ in $(seq 1 40); do
    c=$(upgrade_code "$renamed:$port" "http://$renamed:$port")
    [ "$c" = 403 ] && break
    sleep 0.1
done
[ "$c" = 403 ] || die "a name Avahi no longer reports still accepted ($c)"
c=$(upgrade_code "${own%.local}.lan:$port" "http://${own%.local}.lan:$port")
[ "$c" = 403 ] || die "a non-.local name from Avahi accepted ($c)"
c=$(upgrade_code "$own:$port" "http://$own:$port")
[ "$c" = 101 ] || die "own mDNS name refused ($c)"
echo "ok: only a .local name from Avahi is trusted; a dropped one is forgotten"
stop_all; fake_down

# --- 7. an announced scheme cannot lower the client's transport ----------------------
start h7 --serve-state "$DEVICE" 127.0.0.1:0
port=$(sed -n 's/^serving .* on 127\.0\.0\.1:\([0-9]*\) .*/\1/p' "$tmp/h7.log")
[ -n "$port" ] || die "no port in h7.log"
# client <env...> -- <mode> <args...>: output in $out, exit code in $rc.
client() {
    local envs=()
    while [ "$1" != -- ]; do envs+=("$1"); shift; done; shift
    out=$(env "${envs[@]}" DBUS_SYSTEM_BUS_ADDRESS="$addr" QOREJS_CONNECT_TIMEOUT=2000 \
          timeout 15 "$BIN" "$@" 2>&1 </dev/null); rc=$?
}
# fake_up waits for the "up" line, which an earlier run has left in the log.
fresh_fake() { : >"$tmp/avahi.log"; fake_up "$@"; }
fresh_fake FAKE_AVAHI_RESOLVE="$port mode=state scheme=ws"
# Without a TLS knob the announced ws is used, with a warning for a token.
client QOREJS_REMOTE_TOKEN=tok -- --remote-state "mdns:x (state)" rung5-check.qml
[[ $rc -eq 0 && "$out" == *"RUNG5 ALL PASS"* && "$out" == *"token unencrypted"* ]] \
    || die "plain ws over mdns: rc $rc: $out"
client -- --remote-state "mdns:x (state)" rung5-check.qml
[[ $rc -eq 0 && "$out" != *"unencrypted"* ]] || die "no token, but a warning (rc $rc): $out"
peers() { grep -c 'connected from' "$tmp/h7.log"; }
before=$(peers)
[ "$before" -eq 2 ] || die "expected 2 connections so far, got $before"
for knob in QOREJS_TLS_CA=/nonexistent/ca.pem QOREJS_TLS_INSECURE=1; do
    client "$knob" QOREJS_REMOTE_TOKEN=tok -- --remote-state "mdns:x (state)" rung5-check.qml
    [[ $rc -eq 1 && "$out" == *"announces ws, but ${knob%%=*} is set"* ]] \
        || die "$knob: not refused (rc $rc): $out"
done
fake_down
fresh_fake FAKE_AVAHI_RESOLVE="$port mode=screen scheme=tcp"
client QOREJS_TLS_CA=/nonexistent/ca.pem -- --remote-ui "mdns:x (screen)"
[[ $rc -eq 1 && "$out" == *"announces tcp, but"* ]] || die "tcp not refused (rc $rc): $out"
fake_down
# A scheme that is not one lands nowhere near the URL.
fresh_fake FAKE_AVAHI_RESOLVE="$port mode=state scheme=wss://evil.example/"
client QOREJS_TLS_CA=/nonexistent/ca.pem -- --remote-state "mdns:x (state)" rung5-check.qml
[[ $rc -eq 1 && "$out" == *"announces ws, but"* && "$out" != *evil* ]] \
    || die "a made-up scheme (rc $rc): $out"
[ "$(peers)" -eq "$before" ] || die "a refused client connected anyway"
fake_down
# wss as announced is still followed.
fresh_fake FAKE_AVAHI_RESOLVE="$port mode=state scheme=wss"
client QOREJS_TLS_INSECURE=1 -- --remote-state "mdns:x (state)" rung5-check.qml
[[ "$out" == *"is wss://127.0.0.1:$port"* ]] || die "announced wss not used: $out"
echo "ok: with a TLS knob set, an announced ws/tcp is refused before connecting"
stop_all; fake_down
echo "PASS"
