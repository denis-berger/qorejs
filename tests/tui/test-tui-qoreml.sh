#!/usr/bin/env bash
# Host-independence: the standalone Tui module loads + renders, and the portable
# quit idiom (Qt.quit()/Qt.exit()) works, under BOTH hosts —
#   * qoreml: minimal Qt-core+QML runtime, no QtGui/QtQuick, no qorejs
#   * qorejs:  the batteries-included host
# The fixture uses only Tui + QtQml (Timer, Qt.quit) — no qorejs-only globals.
set -u
cd "$(dirname "$0")"

QOREJS_BIN="${QOREJS_BIN:-../../build/qorejs}"
bindir="$(cd "$(dirname "$QOREJS_BIN")" && pwd)"
QOREML="$bindir/qoreml"
QOREJS="$bindir/qorejs"
QML_PATH="$bindir/qml"
FIXTURE="fixtures/qoreml-smoke.qml"   # Label "QOREML_OK" + Timer{ onTriggered: Qt.quit() }

check() {  # name  cmd...
    local name="$1"; shift
    local out rc clean
    out=$(timeout 8 "$@" 2>&1 </dev/null); rc=$?
    clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
    if [[ $rc -ne 0 ]]; then
        echo "FAIL: $name exited $rc (expected 0 via Qt.quit)"; echo "$clean"; return 1
    fi
    printf '%s' "$clean" | grep -q 'QOREML_OK' || {
        echo "FAIL: $name — QOREML_OK missing"; echo "$clean"; return 1
    }
    echo "  $name: OK"
}

if [[ ! -x "$QOREML" ]]; then
    echo "SKIP: qoreml not built at $QOREML"
    exit 0
fi

check "qoreml" "$QOREML" -I "$QML_PATH" "$FIXTURE" || exit 1
check "qorejs"  "$QOREJS" "$FIXTURE"                 || exit 1
echo "OK"
