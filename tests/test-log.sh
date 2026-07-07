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

# --- 6. Log.history() ring snapshot (the future LogView data source) ---
#   Plain indexed loop, not .filter/.map: a QVariantList from Q_INVOKABLE is a
#   Qt sequence, not a true JS Array (quirk #10 family) — length + indexing work,
#   Array methods are not guaranteed. grep out the result line: the inf("hi")
#   record itself is also written to stdout by the chained handler.
res=$("$BIN" -e 'Log.get("n").inf("hi"); const h=Log.history(); let n=0,c="?"; for(let i=0;i<h.length;i++){ if(h[i].msg==="hi"){n++;c=h[i].category;} } console.log("N="+n+" C="+c)' 2>/dev/null | grep '^N=')
check "$res" "N=1 C=n" "history() captures the JS logger record with its category"

# --- 7. hexdump: deferred formatting + canonical layout ---
#   Default level dbg; debug OFF → buffer never read, nothing emitted.
out=$("$BIN" -e 'Log.setRules("m.debug=false"); Log.get("m").hexdump("f", new Uint8Array([72,105]))' 2>/dev/null)
check "$out" "" "hexdump not emitted when debug gated off (deferred formatting)"
#   debug ON → label line + offset/hex/ASCII for "Hi".
out=$("$BIN" -e 'Log.setRules("m.debug=true"); Log.get("m").hexdump("f", new Uint8Array([72,105]))' 2>/dev/null)
check "$out" "$(printf 'f\n00000000  48 69                                            |Hi|')" "hexdump layout (label + offset + hex + ASCII)"
#   Plain Array of ints, incl. non-printables (0x00/0xff/0x09 → '.').
out=$("$BIN" -e 'Log.get("m").hexdump(null, [65,66,67,0,255,9])' 2>/dev/null)
check "$out" "00000000  41 42 43 00 ff 09                                |ABC...|" "hexdump accepts a plain Array; non-printables render as '.'"
#   Raw ArrayBuffer (qorejs's QByteArray type) bridges back via toVariant.
out=$("$BIN" -e 'const ab=new ArrayBuffer(3); const v=new Uint8Array(ab); v[0]=88;v[1]=89;v[2]=90; Log.get("m").hexdump("ab", ab)' 2>/dev/null)
check "$out" "$(printf 'ab\n00000000  58 59 5a                                         |XYZ|')" "hexdump accepts a raw ArrayBuffer"
#   Level override: inf gated off → silent; a non-dbg level honors its own gate.
out=$("$BIN" -e 'Log.setRules("m.info=false"); Log.get("m").hexdump("x", [1], "inf")' 2>/dev/null)
check "$out" "" "hexdump inf-level honors the info gate"

# --- 8. FileBackend: writes decorated lines; per-backend filter independent of source gate ---
#   The stderr chain still writes every record that passed the source gate
#   (redirected away with 2>/dev/null); the FILE gets only what the backend's
#   own filter accepts — demonstrating the per-backend filter is a second gate.
logf=$(mktemp) || { echo "FAIL: mktemp"; exit 1; }
"$BIN" -e "const fb=Log.fileBackend('$logf'); Log.addBackend(fb); Log.get('net').inf('hello'); Log.get('net').wrn('careful')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q '\[INF\] \[net\] hello'   || { echo "FAIL: file backend writes inf line"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[net\] careful' || { echo "FAIL: file backend writes wrn line"; fails=$((fails+1)); }
#   per-category filter: net min=wrn → inf suppressed IN THE FILE (still on stderr),
#   wrn kept.
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('net','wrn'); Log.addBackend(fb); Log.get('net').inf('DROPPED'); Log.get('net').wrn('KEPT')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'DROPPED'                 && { echo "FAIL: file backend filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[net\] KEPT'    || { echo "FAIL: file backend filter keeps wrn"; fails=$((fails+1)); }
#   default-level filter: categories with no explicit rule use setDefaultLevel.
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setDefaultLevel('wrn'); Log.addBackend(fb); Log.get('a').inf('drop'); Log.get('b').wrn('keep')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'drop'                    && { echo "FAIL: default filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[WRN\] \[b\] keep'      || { echo "FAIL: default filter keeps wrn"; fails=$((fails+1)); }
#   wildcard filter: 'js.*' matches 'js.net' → inf suppressed, err kept.
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('js.*','err'); Log.addBackend(fb); Log.get('js.net').inf('WDROP'); Log.get('js.net').err('WKEEP')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q 'WDROP'                  && { echo "FAIL: wildcard filter should suppress inf"; fails=$((fails+1)); }
echo "$fc" | grep -q '\[ERR\] \[js.net\] WKEEP' || { echo "FAIL: wildcard filter keeps err"; fails=$((fails+1)); }
#   specificity: exact 'js.net' overrides glob 'js.*' for that category only
#   (js.net.inf passes despite js.* = err; js.other.inf still suppressed).
"$BIN" -e "const fb=Log.fileBackend('$logf'); fb.setFilter('js.*','err'); fb.setFilter('js.net','dbg'); Log.addBackend(fb); Log.get('js.net').inf('OVERRIDE'); Log.get('js.other').inf('STILLDROP')" >/dev/null 2>&1
fc=$(cat "$logf" 2>/dev/null)
echo "$fc" | grep -q '\[INF\] \[js.net\] OVERRIDE' || { echo "FAIL: exact filter should override glob"; fails=$((fails+1)); }
echo "$fc" | grep -q 'STILLDROP'              && { echo "FAIL: glob js.* still suppresses non-exact category"; fails=$((fails+1)); }
rm -f "$logf"

# --- 9. Log.logged() — main-thread change signal, coalesced per loop turn ---
#   Two logs in one turn collapse to a SINGLE deferred-flush emit (the LogView
#   change signal). A third log after the first flush yields a second emit.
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
#   A fullscreen LogView app mutes so records don't corrupt the alt-screen (§7).
#   Muted err() must NOT reach stderr, but MUST still land in history().
err=$("$BIN" -e 'Log.muteChain(true); Log.get("net").err("SILENT_LINE")' 2>&1 1>/dev/null)
echo "$err" | grep -q 'SILENT_LINE' && { echo "FAIL: muteChain should suppress the stderr chain"; fails=$((fails+1)); }
out=$("$BIN" -e 'Log.muteChain(true); Log.get("net").err("X"); Log.muteChain(false); console.log("H="+Log.history().some(r=>r.msg==="X"))' 2>/dev/null | grep '^H=')
check "$out" "H=true" "muteChain still records to the ring (only the chain is muted)"

if [[ "$fails" -eq 0 ]]; then echo "ok: test-log"; exit 0; fi
echo "FAIL: test-log ($fails assertion(s))"
exit 1
