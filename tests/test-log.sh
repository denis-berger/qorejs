#!/usr/bin/env bash
# Log plugin (lib/log) tests — the dispatch spine + JS-mode logger factory.
# Driven from bash because the assertions need to separate stdout from stderr
# (the chain must reproduce qorejs's debug/info→stdout, warn/error→stderr
# routing exactly — the load-bearing no-op property of the handler swap).
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$0")" && pwd)/../build/qorejs";; esac
[[ -x "$BIN" ]] || { echo "qorejs binary not found at $BIN" >&2; exit 1; }
fails=0
check() { if [[ "$1" != "$2" ]]; then echo "FAIL: $3: got [$1], want [$2]"; fails=$((fails+1)); fi; }

# --- 1. Chain reproduces today's routing (the front-loaded risk) ---
out=$("$BIN" -e 'console.log("lo"); console.warn("wa")' 2>/dev/null)
check "$out" "lo" "console.log → stdout"
err=$("$BIN" -e 'console.log("lo"); console.warn("wa")' 2>&1 1>/dev/null)
check "$err" "wa" "console.warn → stderr"

# --- 2. Log.get factory: inf (Info) → stdout, err (Critical) → stderr ---
out=$("$BIN" -e 'Log.get("net").inf("connected", "hostA")' 2>/dev/null)
check "$out" "connected hostA" "inf varargs join → stdout"
err=$("$BIN" -e 'Log.get("net").err("boom")' 2>&1 1>/dev/null)
check "$err" "boom" "err → stderr"

# --- 3. Category gating + setRules: m.info=false silences inf, keeps wrn ---
#   (setFilterRules REPLACES not stacks — spike #3 #5 — so setRules must merge;
#    this also confirms runtime categories created before the rule are affected.)
out=$("$BIN" -e 'Log.setRules("m.info=false"); const L=Log.get("m"); L.inf("silent"); L.wrn("loud")' 2>/dev/null)
check "$out" "" "inf gated off → nothing on stdout"
err=$("$BIN" -e 'Log.setRules("m.info=false"); const L=Log.get("m"); L.wrn("loud")' 2>&1 1>/dev/null)
check "$err" "loud" "wrn still passes under m.info=false"

# --- 3b. setRules MERGES (two calls both apply; Qt's setFilterRules would drop the first) ---
out=$("$BIN" -e 'Log.setRules("a.info=false"); Log.setRules("b.info=false"); Log.get("a").inf("A"); Log.get("b").inf("B")' 2>/dev/null)
check "$out" "" "setRules merges: both a and b silenced after separate calls"

# --- 4. Lazy thunk: not evaluated when the gate is off, evaluated when on ---
#   debug off → neither the thunk's side-effect nor its return appears.
out=$("$BIN" -e 'Log.setRules("m.debug=false"); Log.get("m").dbg(() => { console.log("SIDE"); return "val" })' 2>/dev/null)
check "$out" "" "lazy thunk not evaluated when debug gated off"
out=$("$BIN" -e 'Log.setRules("m.debug=true"); Log.get("m").dbg(() => { console.log("SIDE"); return "val" })' 2>/dev/null)
check "$out" "$(printf 'SIDE\nval')" "lazy thunk evaluated when debug on (side-effect then return)"

# --- 5. Overload arity (trailing-default QJSValue params — quirk #11) ---
out=$("$BIN" -e 'Log.get("n").inf("only-msg")' 2>/dev/null)
check "$out" "only-msg" "1-arg inf"
out=$("$BIN" -e 'Log.get("n").inf("a", "b", "c", "d")' 2>/dev/null)
check "$out" "a b c d" "4-arg inf"

if [[ "$fails" -eq 0 ]]; then echo "ok: test-log"; exit 0; fi
echo "FAIL: test-log ($fails assertion(s))"
exit 1
