#!/usr/bin/env bash
# lib/log: debug and info go to stdout, warnings and errors to stderr, as without it.
set -u
BIN="$(realpath "${QOREJS_BIN:-$(dirname "$0")/../build/qorejs}")"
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
#   setRules() adds to what is there, where Qt's setFilterRules() replaces it.
out=$("$BIN" -e 'Log.setRules("m.info=false"); const L=Log.get("m"); L.inf("silent"); L.wrn("loud")' 2>/dev/null)
check "$out" "" "inf gated off → nothing on stdout"
err=$("$BIN" -e 'Log.setRules("m.info=false"); const L=Log.get("m"); L.wrn("loud")' 2>&1 1>/dev/null)
check "$err" "loud" "wrn still passes under m.info=false"

# --- 3b. setRules MERGES (two calls both apply; Qt's setFilterRules would drop the first) ---
out=$("$BIN" -e 'Log.setRules("a.info=false"); Log.setRules("b.info=false"); Log.get("a").inf("A"); Log.get("b").inf("B")' 2>/dev/null)
check "$out" "" "setRules merges: both a and b silenced after separate calls"

# --- 4. Lazy thunk: not evaluated when the gate is off, evaluated when on ---
out=$("$BIN" -e 'Log.setRules("m.debug=false"); Log.get("m").dbg(() => { console.log("SIDE"); return "val" })' 2>/dev/null)
check "$out" "" "lazy thunk not evaluated when debug gated off"
out=$("$BIN" -e 'Log.setRules("m.debug=true"); Log.get("m").dbg(() => { console.log("SIDE"); return "val" })' 2>/dev/null)
check "$out" "$(printf 'SIDE\nval')" "lazy thunk evaluated when debug on (side-effect then return)"

# --- 5. Overload arity (trailing-default QJSValue params — quirk #11) ---
out=$("$BIN" -e 'Log.get("n").inf("only-msg")' 2>/dev/null)
check "$out" "only-msg" "1-arg inf"
out=$("$BIN" -e 'Log.get("n").inf("a", "b", "c", "d")' 2>/dev/null)
check "$out" "a b c d" "4-arg inf"

# --- 6. Log.history() ring snapshot (the future LogView data source) ---
#   The list has no Array methods for certain (quirk #10). The record itself is on stdout, too.
res=$("$BIN" -e 'Log.get("n").inf("hi"); const h=Log.history(); let n=0,c="?"; for(let i=0;i<h.length;i++){ if(h[i].msg==="hi"){n++;c=h[i].category;} } console.log("N="+n+" C="+c)' 2>/dev/null | grep '^N=')
check "$res" "N=1 C=n" "history() captures the JS logger record with its category"

# --- 7. hexdump: deferred formatting + canonical layout ---
out=$("$BIN" -e 'Log.setRules("m.debug=false"); Log.get("m").hexdump("f", new Uint8Array([72,105]))' 2>/dev/null)
check "$out" "" "hexdump not emitted when debug gated off (deferred formatting)"
out=$("$BIN" -e 'Log.setRules("m.debug=true"); Log.get("m").hexdump("f", new Uint8Array([72,105]))' 2>/dev/null)
check "$out" "$(printf 'f\n00000000  48 69                                            |Hi|')" "hexdump layout (label + offset + hex + ASCII)"
out=$("$BIN" -e 'Log.get("m").hexdump(null, [65,66,67,0,255,9])' 2>/dev/null)
check "$out" "00000000  41 42 43 00 ff 09                                |ABC...|" "hexdump accepts a plain Array; non-printables render as '.'"
out=$("$BIN" -e 'const ab=new ArrayBuffer(3); const v=new Uint8Array(ab); v[0]=88;v[1]=89;v[2]=90; Log.get("m").hexdump("ab", ab)' 2>/dev/null)
check "$out" "$(printf 'ab\n00000000  58 59 5a                                         |XYZ|')" "hexdump accepts a raw ArrayBuffer"
out=$("$BIN" -e 'Log.setRules("m.info=false"); Log.get("m").hexdump("x", [1], "inf")' 2>/dev/null)
check "$out" "" "hexdump inf-level honors the info gate"

# --- 8. FileBackend: writes decorated lines; per-backend filter independent of source gate ---
#   What gets into the file is for the filter of the backend, stderr has all.
logf=$(mktemp) || { echo "FAIL: mktemp"; exit 1; }
"$BIN" -e "const fb=Log.fileBackend('$logf'); Log.addBackend(fb); Log.get('net').inf('hello'); Log.get('net').wrn('careful')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q '\[INF\] \[net\] hello'   || { echo "FAIL: file backend writes inf line"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[net\] careful' || { echo "FAIL: file backend writes wrn line"; fails=$((fails+1)); }
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('net','wrn'); Log.addBackend(fb); Log.get('net').inf('DROPPED'); Log.get('net').wrn('KEPT')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'DROPPED'                 && { echo "FAIL: file backend filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[net\] KEPT'    || { echo "FAIL: file backend filter keeps wrn"; fails=$((fails+1)); }
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setDefaultLevel('wrn'); Log.addBackend(fb); Log.get('a').inf('drop'); Log.get('b').wrn('keep')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'drop'                    && { echo "FAIL: default filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[b\] keep'      || { echo "FAIL: default filter keeps wrn"; fails=$((fails+1)); }
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('js.*','err'); Log.addBackend(fb); Log.get('js.net').inf('WDROP'); Log.get('js.net').err('WKEEP')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'WDROP'                  && { echo "FAIL: wildcard filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[ERR\] \[js.net\] WKEEP' || { echo "FAIL: wildcard filter keeps err"; fails=$((fails+1)); }
#   'js.net' is more exact than 'js.*'.
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('js.*','err'); fb.setFilter('js.net','dbg'); Log.addBackend(fb); Log.get('js.net').inf('OVERRIDE'); Log.get('js.other').inf('STILLDROP')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q '\[INF\] \[js.net\] OVERRIDE' || { echo "FAIL: exact filter should override glob"; fails=$((fails+1)); }
echo "$fc" | grep -q 'STILLDROP'              && { echo "FAIL: glob js.* still suppresses non-exact category"; fails=$((fails+1)); }
rm -f "$logf"

# --- 9. Log.logged() — main-thread change signal, coalesced per loop turn ---
#   Once for all records of a turn: two and one make two.
out=$("$BIN" -e '
let n = 0;
Log.logged.connect(() => { n++; });
Log.get("net").inf("a"); Log.get("net").inf("b");   // coalesce → 1 emit
setTimeout(() => {
  Log.get("net").inf("c");                          // next turn → 2nd emit
  setTimeout(() => { console.log("N="+n); exit(0); }, 10);
}, 10);
' 2>/dev/null | grep '^N=')
check "$out" "N=2" "Log.logged coalesces per turn (2 bursts → 2 emits)"

# --- 10. Log.muteChain(): suppress the stderr chain, keep the ring ---
#   For a program in full screen: nothing on stderr, all in history().
err=$("$BIN" -e 'Log.muteChain(true); Log.get("net").err("SILENT_LINE")' 2>&1 1>/dev/null)
echo "$err" | grep -q 'SILENT_LINE' && { echo "FAIL: muteChain should suppress the stderr chain"; fails=$((fails+1)); }
out=$("$BIN" -e 'Log.muteChain(true); Log.get("net").err("X"); Log.muteChain(false); console.log("H="+Log.history().some(r=>r.msg==="X"))' 2>/dev/null | grep '^H=')
check "$out" "H=true" "muteChain still records to the ring (only the chain is muted)"

if [[ "$fails" -eq 0 ]]; then echo "ok: test-log"; exit 0; fi
echo "FAIL: test-log ($fails assertion(s))"
exit 1
