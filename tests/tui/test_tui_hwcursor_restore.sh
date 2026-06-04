#!/usr/bin/env bash
# v0.8: RawMode teardown resets the DECSCUSR cursor shape (ESC[0 q) on exit.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# Keep escapes intact (do NOT strip) so we can find the raw reset sequence.
out=$(script -qc "$BIN fixtures/tui_hwcursor_restore.qml" /dev/null 2>&1)
needle=$(printf '\x1b[0 q')

if printf '%s' "$out" | grep -aqF "$needle"; then
    echo "OK"
else
    echo "FAIL: cursor-shape reset (ESC[0 q) not found in teardown"
    exit 1
fi
