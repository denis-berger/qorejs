#!/usr/bin/env bash
# "The import is the seam" — the claim that a document runs LOCAL or REMOTE
# unchanged, tested rather than asserted.
#
# examples/device/local/Device/ is a hand-written module offering the same
# interface the client codegens from a remote device (same properties, same
# signal, Promise-returning methods, set<Name>() writers). This test runs the
# two REMOTE fixtures against it with no server, no codegen and no --remote-state
# — same files, only the module behind `import Device` differs. If the local and
# generated shapes ever drift apart, this is what notices.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
LOCAL="../../examples/device/local"

# 1) the seam mechanics fixture: streaming, method Promise, signal, write-back.
#    Locally "streaming" is just property NOTIFY and a "method call" resolves an
#    already-settled Promise — which is exactly the point: the app can't tell.
out=$(QML_IMPORT_PATH="$LOCAL" "$BIN" rung5-check.qml 2>&1)
printf '%s' "$out" | grep -q 'RUNG5 ALL PASS' \
    || { echo "FAIL: seam mechanics against the local module"; echo "$out"; exit 1; }

# 2) the Tui render fixture, on a buffer TTY.
tui=$(QML_IMPORT_PATH="$LOCAL" QOREJS_TTY=buffer "$BIN" fixtures/rung5-tui.qml 2>&1)
printf '%s' "$tui" | grep -q 'RUNG5_TUI_OK' \
    || { echo "FAIL: Tui render against the local module"; echo "$tui"; exit 1; }

# 3) and the actual example app document loads and renders the same way.
app=$(QML_IMPORT_PATH="$LOCAL" QOREJS_TTY=buffer timeout 5 "$BIN" ../../examples/device/app.qml 2>&1)
printf '%s' "$app" | grep -qi 'error\|is not a function\|undefined is not' \
    && { echo "FAIL: app.qml errored against the local module"; echo "$app"; exit 1; }

echo "OK"
