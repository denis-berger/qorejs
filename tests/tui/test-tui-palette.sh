#!/usr/bin/env bash
# v0.7 milestone 2: color-tier detection from $NO_COLOR / $COLORTERM / $TERM.
set -uo pipefail
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
F=fixtures/tui-palette.qml

# Run qorejs with a controlled env. Strip any inherited tty / color hints
# so each scenario starts from a known state.
probe() {
    env -i HOME="$HOME" PATH="$PATH" "$@" "$BIN" "$F" 2>&1 | tr -d '\r' | tail -1 || echo "exit code ${PIPESTATUS[0]}"
}

expect() {
    local got="$1" want="$2" name="$3"
    if [[ "$got" != "$want" ]]; then
        echo "FAIL ($name): expected '$want', got '$got'"
        exit 1
    fi
}

expect "$(probe NO_COLOR=1 COLORTERM=truecolor TERM=xterm-256color)" "mono"      "NO_COLOR overrides everything"
expect "$(probe COLORTERM=truecolor TERM=xterm)"                    "truecolor" "COLORTERM=truecolor"
expect "$(probe COLORTERM=24bit TERM=xterm)"                        "truecolor" "COLORTERM=24bit"
expect "$(probe COLORTERM=TrueColor TERM=xterm)"                    "truecolor" "COLORTERM case-insensitive"
expect "$(probe TERM=xterm-256color)"                               "256"       "256color from TERM"
expect "$(probe TERM=screen-256color)"                              "256"       "screen-256color"
expect "$(probe TERM=xterm)"                                        "16"        "fallback to 16"
expect "$(probe)"                                                   "16"        "no env at all"

echo "OK"
