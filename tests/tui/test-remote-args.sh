#!/usr/bin/env bash
# Argument/dispatch validation for the --serve / --remote-ui binary modes.
# Deterministic, no sockets or PTY — just checks each error path exits non-zero
# with a helpful message. Complements the round-trip tests.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

fails=0
# expect_fail <label> <needle> <args...>
expect_fail() {
    local label="$1" needle="$2"; shift 2
    local out rc
    out=$("$BIN" "$@" 2>&1 </dev/null); rc=$?
    if [ "$rc" -eq 0 ]; then
        echo "FAIL: [$label] expected non-zero exit, got 0"; echo "  out: $out"; fails=1; return
    fi
    if ! printf '%s' "$out" | grep -q "$needle"; then
        echo "FAIL: [$label] missing '$needle'"; echo "  out: $out"; fails=1; return
    fi
    echo "ok: $label"
}

expect_fail "serve-no-qml"       "requires a .qml"        --serve
expect_fail "serve-bad-port"     "invalid host:port"      --serve fixtures/serve-app.qml 1.2.3.4:99999
expect_fail "serve-listen-fail"  "listen failed on"       --serve fixtures/serve-app.qml 203.0.113.1:4242
expect_fail "remoteui-no-arg"    "requires a host:port"   --remote-ui
expect_fail "remoteui-no-colon"  "expects host:port"      --remote-ui nohostport
expect_fail "remoteui-non-tty"   "not a tty"              --remote-ui 127.0.0.1:4242

[ "$fails" -eq 0 ] && echo "OK" || exit 1
