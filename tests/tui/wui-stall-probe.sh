#!/usr/bin/env bash
# The §9.6a stall probe (plans/020-wui.md): numbers for the thread-per-connection
# decision. NOT part of run-tests.sh — a measurement, not a check (its pinned
# characterization is test-wui-rung1.sh §12). Run it on the target board too:
#
#   tests/tui/wui-stall-probe.sh                   # defaults below
#   TABS="1 8 32" SECS=10 RATE=20 ROWS=20000 tests/tui/wui-stall-probe.sh
#
# 1. blocking kinds: tab B's ping round trip while tab A's handler spins,
#    runs a synchronous SQLite scan, or round-trips JSON (wui-dom-check.js stall);
# 2. load: TABS tabs each ping RATE times a second (under the §9.9b limit of
#    100 frames/s per connection) for SECS s, spread over client processes of
#    PER_PROC tabs so the client side is not the bottleneck: total rate, RTT
#    percentiles, the server's CPU share over the window — ~100% is the one
#    thread saturated, whatever the core count — and its CPU per ping, whose
#    inverse is the ceiling on events/s the one thread can ever serve.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
TABS="${TABS:-1 4 16 32}"
SECS="${SECS:-5}"
RATE="${RATE:-50}"
PER_PROC="${PER_PROC:-4}"
ROWS="${ROWS:-100000}"

tmp=$(mktemp -d)
srv_pid=""
cleanup() { [ -n "$srv_pid" ] && kill "$srv_pid" 2>/dev/null; rm -rf "$tmp"; }
trap cleanup EXIT

QOREJS_MAX_SESSIONS=$(( ${TABS##* } * 2 + 8 )) "$BIN" --serve-web fixtures/wui-stall.qml 127.0.0.1:0 >"$tmp/srv.log" 2>&1 &
srv_pid=$!
port=""
for _ in $(seq 1 100); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$tmp/srv.log" | head -1)
    [ -n "$port" ] && break
    sleep 0.05
done
[ -n "$port" ] || { cat "$tmp/srv.log"; echo "server never announced a port"; exit 1; }

cpu=$(sed -n 's/^model name[[:space:]]*: //p' /proc/cpuinfo | head -1)
echo "host: ${cpu:-?}, $(nproc) cores; rows=$ROWS"
echo
echo "== blocking kinds (B's ping while A's handler runs) =="
timeout 120 "$BIN" wui-dom-check.js stall "127.0.0.1:$port" "$ROWS" 2>&1 | grep -E '^(BASE|STALL |FAIL)'

ticks() { awk '{ print $14 + $15 }' "/proc/$srv_pid/stat"; }
hz=$(getconf CLK_TCK)
echo
echo "== load: each tab pings ${RATE}/s for ${SECS}s =="
printf '%6s %8s %9s %9s %9s %9s %8s %10s\n' tabs pings "rate/s" median p95 max "srv cpu" "cpu/ping"
for n in $TABS; do
    procs=$(( (n + PER_PROC - 1) / PER_PROC ))
    left=$n
    pids=()
    # Everyone connects and warms up first; the measured window opens at
    # startAt, so engine creation stays out of the server's CPU sample.
    start_ms=$(( $(date +%s%3N) + 3000 + n * 60 ))
    for p in $(seq 1 "$procs"); do
        k=$(( left < PER_PROC ? left : PER_PROC )); left=$(( left - k ))
        timeout $(( SECS + 90 )) "$BIN" wui-dom-check.js stall-load "127.0.0.1:$port" "$k" "$SECS" "$start_ms" "$RATE" \
            >"$tmp/load.$p" 2>&1 &
        pids+=($!)
    done
    sleep "$(echo "($start_ms - $(date +%s%3N)) / 1000" | bc -l)"
    c0=$(ticks)
    sleep "$SECS"
    c1=$(ticks)
    wait "${pids[@]}"
    if grep -q '^FAIL' "$tmp"/load.*; then grep -h '^FAIL' "$tmp"/load.*; exit 1; fi
    sed -n 's/^RTTS //p' "$tmp"/load.* | tr ',' '\n' | grep -v '^$' | sort -g \
        | awk -v n="$n" -v secs="$SECS" -v c="$((c1 - c0))" -v hz="$hz" '
            { v[NR] = $1 }
            END {
                if (NR == 0) { print "no samples"; exit }
                p95 = int(NR * 0.95) + 1; if (p95 > NR) p95 = NR
                cpu = c / hz
                printf "%6d %8d %9.0f %7.2fms %7.2fms %7.2fms %7.0f%% %8.0fus\n", n, NR, NR / secs,
                    v[int(NR * 0.5) + 1], v[p95], v[NR], 100 * cpu / secs, 1e6 * cpu / NR
            }'
    rm -f "$tmp"/load.*
done
