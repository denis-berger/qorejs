#!/usr/bin/env bash
# requires: network
# StreamTty exit-restore (§5.3): a fullscreen Screen over a TcpSocket, mouse
# tracking on, exits normally — the client (a separate collector process) must
# receive the restore sequence (disable mouse, show cursor, leave alt-screen).
# Two processes on purpose: the host writes the restore at aboutToQuit as its
# loop unwinds, so a same-process loopback receiver could never observe it.
# Covers the aboutToQuit -> TuiTerminal::stop() hook for a non-self-restoring
# tty. See fixtures/tui-streamtty-{collector,restore}.qml.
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
