#!/usr/bin/env bash
# Interactive REPL surface tests (`qorejs -i`). Driven from bash because the
# assertions are about piped-stdin behavior and exit codes, not "exit 0".
#
# Behavior under test mirrors Node's REPL: EOF (Ctrl-D / closed pipe) ends the
# session and abandons any pending async. So async cases hold the pipe open
# (`( …; sleep ) |`) to simulate interactive typing and let timers/promises
# fire before EOF arrives.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
fails=0
fail() { echo "FAIL: $1"; fails=$((fails+1)); }

# --- arithmetic, one line ---
out=$(echo '1+1' | "$BIN" -i)
[[ "$out" == "2" ]] || fail "1+1: got '$out', want '2'"

# --- multiple lines in one stream ---
out=$(printf '1+1\n6*7\n' | "$BIN" -i)
grep -qx 2 <<<"$out" || fail "two-line: missing '2' in:\n$out"
grep -qx 42 <<<"$out" || fail "two-line: missing '42' in:\n$out"

# --- `var` statements stay quiet; REPL state persists across lines ---
out=$(printf 'var x = 40\nx + 2\n' | "$BIN" -i)
[[ "$out" == "42" ]] || fail "state persist: got '$out', want '42'"

# --- multi-line block via brace balancing ---
out=$(printf 'function add(a,b){\nreturn a+b\n}\nadd(2,3)\n' | "$BIN" -i)
[[ "$out" == "5" ]] || fail "multiline fn: got '$out', want '5'"

# --- a runtime error prints but does NOT kill the session (exit 0) ---
out=$(printf 'undefinedVar\n1+1\n' | "$BIN" -i 2>/dev/null); rc=$?
[[ "$rc" -eq 0 ]] || fail "error should not set exit code (got $rc)"
grep -q "Uncaught ReferenceError: undefinedVar is not defined" <<<"$out" \
    || fail "error: missing 'Uncaught ReferenceError' in:\n$out"
grep -qx 2 <<<"$out" || fail "error: session did not continue with '2'"

# --- Qt namespace is live in the REPL ---
out=$(printf 'Qt.formatDateTime(new Date(2024,0,15),"yyyy")\n' | "$BIN" -i)
[[ "$out" == "2024" ]] || fail "Qt namespace: got '$out', want '2024'"

# --- empty stream = immediate EOF, exit 0 ---
printf '' | "$BIN" -i >/dev/null 2>&1; rc=$?
[[ "$rc" -eq 0 ]] || fail "empty EOF: got exit $rc, want 0"

# --- the last line of a pipe needs no newline ---
out=$(printf 'print(1)' | "$BIN" -i 2>&1)
[[ "$out" == "1" ]] || fail "no final newline: got '$out', want '1'"
out=$(printf '1+1\nfunction f() {' | "$BIN" -i 2>&1)
grep -qx 2 <<<"$out" && grep -q 'SyntaxError' <<<"$out" \
    || fail "a block left open at EOF is not reported:\n$out"

# --- exit(n) on the last line is not undone by the EOF behind it ---
for src in 'exit(3)\n' 'exit(3)'; do
    printf "$src" | "$BIN" -i >/dev/null 2>&1; rc=$?
    [[ "$rc" -eq 3 ]] || fail "exit(3) as '$src': got $rc, want 3"
done

# --- async + exit(): keep the pipe open so the timer fires before EOF ---
( printf 'setTimeout(function(){exit(7)},50)\n'; sleep 0.3 ) | "$BIN" -i >/dev/null 2>&1; rc=$?
[[ "$rc" -eq 7 ]] || fail "async exit(7): got $rc, want 7"

# --- async output interleaves with the prompt (loop stays alive) ---
out=$( ( printf 'setTimeout(function(){console.log("hi")},30)\n'; sleep 0.3 ) | "$BIN" -i 2>/dev/null )
grep -qx hi <<<"$out" || fail "async interleave: missing 'hi' in:\n$out"

# --- Promise results auto-print their resolved value ---
out=$( ( printf 'new Promise(function(res){setTimeout(function(){res("resolved!")},40)})\n'; sleep 0.3 ) | "$BIN" -i 2>/dev/null )
grep -q "Promise { <pending> }" <<<"$out" || fail "promise: missing placeholder in:\n$out"
grep -qx "=> resolved!" <<<"$out" || fail "promise: missing resolved value in:\n$out"

# --- what is thrown need not be an Error, and an Error need not be thrown ---
out=$(printf 'throw "a string"\nnew Error("only a value")\nthrow new RangeError("r")\n1+1\n' | "$BIN" -i 2>/dev/null)
for want in 'Uncaught a string' 'Error: only a value' 'Uncaught RangeError: r' 2; do
    grep -qx "$want" <<<"$out" || fail "thrown values: missing '$want' in:\n$out"
done

# --- evaluateLogged() inside evaluateLogged(): the outer one captures on ---
out=$("$BIN" -e 'var r = repl.evaluateLogged("console.log(1); var i = repl.evaluateLogged(\"console.log(2)\"); console.log(3)");
                 print(JSON.stringify([r.log, i.log])); exit(0)' 2>&1)
[[ "$out" == '["1\n3\n","2\n"]' ]] || fail "nested evaluateLogged: got $out"

# --- -i / --interactive both work ---
echo '1+1' | "$BIN" --interactive | grep -qx 2 \
    || fail "--interactive alias did not evaluate"

if (( fails > 0 )); then
    echo "$fails REPL check(s) failed."
    exit 1
fi
echo "OK: repl"
