#!/usr/bin/env bash
# Headless regression test for lib/cli-view.qml — the deterministic sibling of
# test-cli-view.sh (which is pty-driven). Drives the Screen via its host-facing
# functions and reads state back, so no pty/ANSI scraping. Covers the two
# step-6 follow-up fixes:
#   #1 push/manual refresh preserves the table cursor (old code reset to 0);
#   #2 a `set` submits only dirty fields (old code re-sent the whole row).
# Sets QOREJS_TTY=buffer so the Screen renders into the buffer test double
# (captured, not stdout) — the assertions run purely on function calls.
set -u
cd "$(dirname "$0")/.."   # repo root
BIN="${QOREJS_BIN:-./build/qorejs}"

if QOREJS_TTY=buffer "$BIN" tests/fixtures/cli-view-headless.js; then
    exit 0
fi
exit 1
