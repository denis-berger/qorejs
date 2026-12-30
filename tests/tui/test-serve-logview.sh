#!/usr/bin/env bash
# requires: httpserver
# A LogView in a served document (plans/009-tui-remote.md §6.4): all clients share one log, and each
# has to see its own session, name and keys, and nothing of the other. Without QOREJS_SERVE_LOG: it
# must not depend on that.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp); out_a=$(mktemp); out_b=$(mktemp)
srv_pid=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log" "$out_a" "$out_b"; }
trap cleanup EXIT

"$BIN" --serve fixtures/serve-logview-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
srv_pid=$!
port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }

"$BIN" fixtures/serve-render-client.js "$port" a 2000 >"$out_a" 2>&1 &
pid_a=$!
"$BIN" fixtures/serve-render-client.js "$port" b 2000 >"$out_b" 2>&1 &
pid_b=$!
wait "$pid_a"; wait "$pid_b"
kill "$srv_pid" 2>/dev/null; srv_pid=""

# The header proves the document can see its own session name at all.
grep -q 'PANE *s[0-9]' "$out_a" || {
    echo "FAIL: client A's pane never learned its session (Log.origin empty?)"
    cat "$out_a"; exit 1; }

# Rendered cells can be split across diff frames, so match the key glyph next to
# its record text rather than a whole line.
grep -q 'KEY *a' "$out_a" || { echo "FAIL: A's pane never showed A's own keystroke"; cat "$out_a"; exit 1; }
grep -q 'KEY *b' "$out_b" || { echo "FAIL: B's pane never showed B's own keystroke"; cat "$out_b"; exit 1; }
grep -q 'KEY *b' "$out_a" && { echo "FAIL: A's pane showed B's keystroke — panes are not scoped"; exit 1; }
grep -q 'KEY *a' "$out_b" && { echo "FAIL: B's pane showed A's keystroke — panes are not scoped"; exit 1; }

echo "OK"
