#!/usr/bin/env bash
# requires: httpserver
# Whose log record is it (plans/009-tui-remote.md §6.4)? Two clients of one host, and each gets its
# own and none of the other. Three ways to write one: LOAD while the document is made, TICK in a
# Timer, KEY for a key, whose bytes arrive at a socket of the host.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp); out_a=$(mktemp); out_b=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log" "$out_a" "$out_b"; }
trap cleanup EXIT

QOREJS_SERVE_LOG=1 "$BIN" --serve fixtures/serve-origin-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

# Both peers connected at once — the whole point is that they overlap in time.
"$BIN" fixtures/serve-origin-client.js "$port" 1500 a >"$out_a" 2>&1 &
pid_a=$!
"$BIN" fixtures/serve-origin-client.js "$port" 1500 b >"$out_b" 2>&1 &
pid_b=$!
wait "$pid_a"; wait "$pid_b"
kill "$srv_pid" 2>/dev/null; srv_pid=""

tags() { sed -n -e 's/^SAW \(LOAD\|TICK\) \(T[0-9]\+\)$/\2/p' \
                 -e 's/^SAW KEY . \(T[0-9]\+\)$/\1/p' "$1" | sort -u; }
tags_a=$(tags "$out_a")
tags_b=$(tags "$out_b")

for f in "$out_a" "$out_b"; do
    grep -q '^SAW LOAD T' "$f" || {
        echo "FAIL: a peer never received its session's construction-time record"
        echo "--- peer ---"; cat "$f"; echo "--- host ---"; cat "$srv_log"; exit 1; }
    grep -q '^SAW TICK T' "$f" || {
        echo "FAIL: a peer never received its session's async (Timer) record"
        echo "--- peer ---"; cat "$f"; echo "--- host ---"; cat "$srv_log"; exit 1; }
done

# The input path: each peer pressed a different key, and must see only its own.
grep -q '^SAW KEY a ' "$out_a" || {
    echo "FAIL: peer A never received the record its own keystroke logged"
    cat "$out_a"; exit 1; }
grep -q '^SAW KEY b ' "$out_b" || {
    echo "FAIL: peer B never received the record its own keystroke logged"
    cat "$out_b"; exit 1; }
grep -q '^SAW KEY b ' "$out_a" && { echo "FAIL: peer A saw peer B's keystroke"; exit 1; }
grep -q '^SAW KEY a ' "$out_b" && { echo "FAIL: peer B saw peer A's keystroke"; exit 1; }

[ "$(printf '%s\n' "$tags_a" | wc -l)" = "1" ] && [ "$(printf '%s\n' "$tags_b" | wc -l)" = "1" ] || {
    echo "FAIL: a peer saw more than one session's records"
    echo "A: $tags_a"; echo "B: $tags_b"; exit 1; }

[ "$tags_a" != "$tags_b" ] || {
    echo "FAIL: both peers reported the same tag — sessions were not distinct"
    echo "A: $tags_a"; echo "B: $tags_b"; exit 1; }

echo "OK"
