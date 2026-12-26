#!/usr/bin/env bash
# requires: httpserver
# Rung-5 state seam — the DEPLOYMENT claim: both halves run from a binary alone,
# with no qorejs source tree in sight.
#
# The generator (lib/device-proxy.js) and the relay (lib/device-remote.qml) are
# embedded as Qt resources precisely because nothing installs lib/*.js — before
# that, the seam only worked from a checkout. tests/test-qrc-require.js proves
# the `require(":/…")` mechanism; this proves the deployment: copy just the
# binary and its qml/ plugin dir into an empty prefix, run from a directory that
# is not the source tree, and drive a real session through it.
#
# Anything the client still needs from the checkout would surface here as a
# resolve failure — which is the whole point of the test.
set -u
cd "$(dirname "$0")"
here=$(pwd)
BIN="${QOREJS_BIN:-../../build/qorejs}"
[ -x "$BIN" ] || { echo "FAIL: no binary at $BIN"; exit 1; }
bindir=$(cd "$(dirname "$BIN")" && pwd)

tmpd=$(mktemp -d)
pids=""
cleanup() { for p in $pids; do kill "$p" 2>/dev/null; done; rm -rf "$tmpd"; }
trap cleanup EXIT

# A minimal "install": the executable plus the QML plugin dir it resolves
# relative to itself (<exe-dir>/qml — where Qore.HttpServer lives). No lib/,
# no examples/, no tests/.
prefix="$tmpd/opt"
mkdir -p "$prefix"
cp "$bindir/qorejs" "$prefix/qorejs"
[ -d "$bindir/qml" ] && cp -r "$bindir/qml" "$prefix/qml"
QJS="$prefix/qorejs"

# The device and app documents are ordinary user files — copy them out of the
# checkout too, so nothing in the run resolves back into it.
appdir="$tmpd/app"
mkdir -p "$appdir"
cp "$here/../../examples/device/device.qml" "$appdir/device.qml"
cp "$here/rung5-check.qml" "$appdir/check.qml"

# Run from / with an empty QOREJS_PATH: a stray relative resolve has nowhere to
# land, and QML_IMPORT_PATH must not smuggle the checkout's modules in either.
cd /
export QOREJS_PATH=""
unset QML_IMPORT_PATH

log="$tmpd/serve.log"
"$QJS" --serve-state "$appdir/device.qml" 127.0.0.1:0 >"$log" 2>&1 &
pid=$!; pids="$pids $pid"

port=""
for _ in $(seq 1 60); do
    port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$log" | head -1)
    [ -n "$port" ] && break
    kill -0 "$pid" 2>/dev/null || { echo "FAIL: standalone server exited early"; cat "$log"; exit 1; }
    sleep 0.05
done
[ -n "$port" ] || { echo "FAIL: standalone server never announced a port"; cat "$log"; exit 1; }

out=$("$QJS" --remote-state "127.0.0.1:$port" "$appdir/check.qml" 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 ALL PASS' \
    || { echo "FAIL: standalone client"; echo "$out"; echo "--- server:"; cat "$log"; exit 1; }

echo "OK"
