#!/usr/bin/env bash
# requires: network
# A Screen on a socket ends, and the terminal at the other end has to get back what it had: no mouse,
# the cursor, its own screen. That is another process, as this one is over by then
# (fixtures/tui-streamtty-{collector,restore}.qml).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

log=$(mktemp)
trap 'rm -f "$log"; [ -n "${cpid:-}" ] && kill "$cpid" 2>/dev/null' EXIT

# Collector: the "client terminal". Announces its port on stderr, then verifies
# the restore stream and exits 0 (pass) / 1 (fail/timeout).
"$BIN" fixtures/tui-streamtty-collector.qml >>"$log" 2>&1 &
cpid=$!

# Wait for the ephemeral port announcement.
port=""
for _ in $(seq 1 100); do
    port=$(sed -n 's/.*COLLECTOR_PORT=\([0-9]\+\).*/\1/p' "$log" | head -1)
    [ -n "$port" ] && break
    sleep 0.05
done
if [ -z "$port" ]; then
    echo "FAIL: collector never announced a port"; echo "--- log ---"; cat "$log"; exit 1
fi

# Host: drive the Screen over a socket to the collector, then exit.
"$BIN" fixtures/tui-streamtty-restore.qml "$port" >>"$log" 2>&1

# Collector's exit code is the verdict.
wait "$cpid"; rc=$?
cpid=""

if grep -q 'STREAMTTY_RESTORE_OK' "$log" && [ "$rc" -eq 0 ]; then
    echo "OK"
    exit 0
fi
echo "FAIL: restore sequence not observed (rc=$rc)"
echo "--- log ---"; cat "$log"
exit 1
