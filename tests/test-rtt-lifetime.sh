#!/usr/bin/env bash
# An open RttSession keeps the process alive, and close() lets it end (quirk #5). Seen from outside:
# whatever would wait inside keeps the process alive itself.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"

# Skip when the plugins this needs aren't in the build, matching the runner's
# `// requires:` behaviour for .js tests.
PLUGIN_DIR="$(cd "$(dirname "$BIN")" && pwd)/qml/Qore"
for p in JLink Network; do
    if [[ ! -f "$PLUGIN_DIR/$p/qmldir" ]]; then
        echo "SKIP: binding '$p' not built"
        exit 0
    fi
done

SRV_OUT=$(mktemp)
"$BIN" rtt-fake-server.js >"$SRV_OUT" 2>/dev/null </dev/null &
SRV_PID=$!
cleanup() { kill "$SRV_PID" 2>/dev/null; rm -f "$SRV_OUT"; }
trap cleanup EXIT

# Wait for the server to announce its port.
PORT=""
for _ in $(seq 1 50); do
    PORT=$(head -1 "$SRV_OUT" 2>/dev/null)
    [[ -n "$PORT" ]] && break
    sleep 0.1
done
if [[ -z "$PORT" ]]; then
    echo "FAIL: fake rtt server never reported a port"
    exit 1
fi

# --- 1. an open session pins the loop ----------------------------------------
# Nothing else in this process is async, so if the process is still running when
# the timeout fires (exit 124), the session is what kept it alive.
out=$(timeout 3 "$BIN" rtt-lifetime-helper.js "$PORT" </dev/null)
rc=$?
if [[ "$out" != "OPEN" ]]; then
    echo "FAIL: helper did not open the session (got: '$out')"
    exit 1
fi
if [[ $rc -ne 124 ]]; then
    echo "FAIL: an open session did not hold the event loop open (exit $rc, expected 124)"
    exit 1
fi

# --- 2. close() releases it, so the process auto-quits -----------------------
out=$(timeout 10 "$BIN" rtt-lifetime-helper.js "$PORT" close </dev/null)
rc=$?
if [[ "$out" != "CLOSED" ]]; then
    echo "FAIL: helper did not close the session (got: '$out')"
    exit 1
fi
if [[ $rc -ne 0 ]]; then
    echo "FAIL: a closed session did not release the loop (exit $rc, expected 0)"
    exit 1
fi

echo "test-rtt-lifetime: all pass"
