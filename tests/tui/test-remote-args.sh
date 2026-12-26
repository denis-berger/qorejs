#!/usr/bin/env bash
# requires: network httpserver
# Argument/dispatch validation for the four remote binary modes:
# --serve / --remote-ui (screen seam) and --serve-state / --remote-state (state).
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

# expect_absent <label> <needle> <args...> — same run, asserts a string is NOT
# printed. exit() is deferred (quirk #7), so a failure path that doesn't unwind
# keeps executing: a rejected host:port used to go on and print the readiness
# line a harness greps for the port ("serving … on host:0").
expect_absent() {
    local label="$1" needle="$2"; shift 2
    local out rc
    out=$("$BIN" "$@" 2>&1 </dev/null); rc=$?
    if [ "$rc" -eq 0 ]; then
        echo "FAIL: [$label] expected non-zero exit, got 0"; echo "  out: $out"; fails=1; return
    fi
    if printf '%s' "$out" | grep -q "$needle"; then
        echo "FAIL: [$label] unexpected '$needle'"; echo "  out: $out"; fails=1; return
    fi
    echo "ok: $label"
}

expect_fail "serve-no-qml"       "requires a .qml"        --serve
expect_fail "serve-bad-port"     "invalid host:port"      --serve fixtures/serve-app.qml 1.2.3.4:99999
expect_fail "serve-listen-fail"  "listen failed on"       --serve fixtures/serve-app.qml 203.0.113.1:4242
expect_fail "remoteui-no-arg"    "requires a host:port"   --remote-ui
expect_fail "remoteui-no-colon"  "expects host:port"      --remote-ui nohostport
expect_fail "remoteui-non-tty"   "not a tty"              --remote-ui 127.0.0.1:4242

# State seam (--serve-state / --remote-state). The two `-quiet` cases assert the
# rejected runs UNWIND rather than merely exit non-zero: neither may reach the
# readiness line, since a harness greps it for the chosen port.
DEV="../../examples/device/device.qml"
expect_fail   "servestate-no-qml"      "requires a .qml"       --serve-state
expect_fail   "servestate-bad-port"    "invalid host:port"     --serve-state "$DEV" 1.2.3.4:99999
expect_absent "servestate-port-quiet"  "serving "              --serve-state "$DEV" 1.2.3.4:99999
expect_fail   "servestate-listen"      "listen failed on"      --serve-state "$DEV" 203.0.113.1:4242
expect_absent "servestate-listen-quiet" "serving "             --serve-state "$DEV" 203.0.113.1:4242
expect_fail   "remotestate-no-args"    "requires <host:port>"  --remote-state
# One arg is now legal (source serving, §10.3: the device supplies app.qml), so
# the failure moves from an arity check to an unreachable device.
QOREJS_CONNECT_TIMEOUT=1000 \
  expect_fail "remotestate-one-arg" "cannot reach device"  --remote-state 127.0.0.1:1

[ "$fails" -eq 0 ] && echo "OK" || exit 1
