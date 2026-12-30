#!/usr/bin/env bash
# lib/cli-view.qml without a terminal: fixtures/cli-view-headless.js. With keys:
# test-cli-view.sh.
set -u
cd "$(dirname "$0")/.."   # repo root
BIN="${QOREJS_BIN:-./build/qorejs}"

if QOREJS_TTY=buffer "$BIN" tests/fixtures/cli-view-headless.js; then
    exit 0
fi
exit 1
