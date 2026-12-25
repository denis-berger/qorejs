#!/usr/bin/env bash
# Session live-engine cap (plans/011-tui-terminal-abstraction.md §7.3 / wui §9.6a).
# A server must be able to REFUSE a connection gracefully, so exceeding the cap
# yields an invalid Session with an errorString — never a thrown exception.
# Needs an env override, hence a shell test rather than a plain .js one.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"

out=$(QOREJS_MAX_SESSIONS=2 "$BIN" -e '
var a = new Session(), b = new Session(), c = new Session();
print("a=" + a.valid + " b=" + b.valid + " c=" + c.valid);
print("err=" + c.errorString);
a.destroy();
// The cap counts LIVE engines, and teardown is deferred one loop turn.
setTimeout(function () {
    var d = new Session();
    print("after-destroy=" + d.valid);
    d.destroy(); b.destroy();
    exit(0);
}, 50);
' 2>&1)

printf '%s\n' "$out" | grep -q 'a=true b=true c=false' || {
    echo "FAIL: cap not enforced at 2"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q 'err=session cap reached (2 live)' || {
    echo "FAIL: missing/odd errorString"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q 'after-destroy=true' || {
    echo "FAIL: destroy() did not free a slot"; echo "$out"; exit 1; }

echo "OK"
