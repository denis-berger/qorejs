#!/usr/bin/env bash
# CLI surface tests. Driven from bash because the harness's per-file
# convention is "exit 0 on success" — these need to assert exact exit
# codes / stdout / stderr.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
# Resolve to absolute so tests that `cd` elsewhere can still find the binary.
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
fails=0
check() { if [[ "$1" != "$2" ]]; then echo "FAIL: $3: got '$1', want '$2'"; fails=$((fails+1)); fi; }

# --- --version ---
# Expected version is derived from CMakeLists.txt (the single source of truth,
# per CLAUDE.md) so a version bump never silently breaks this test.
ver=$(sed -n 's/^[[:space:]]*VERSION[[:space:]]\+\([0-9][0-9.]*\).*/\1/p' \
      "$(dirname "$0")/../CMakeLists.txt" | head -1)
out=$("$BIN" --version)
check "$out" "qorejs $ver" "--version stdout"

# --- --help exits 0 and mentions Usage ---
"$BIN" --help >/tmp/qorejs-help.out 2>&1
rc=$?
check "$rc" "0" "--help exit code"
grep -q "^Usage:" /tmp/qorejs-help.out || { echo "FAIL: --help missing Usage line"; fails=$((fails+1)); }

# --- no args prints help and exits 1 ---
"$BIN" >/dev/null 2>&1; rc=$?
check "$rc" "1" "no-arg exit code"

# --- -e mode ---
out=$("$BIN" -e 'console.log(1+2)')
check "$out" "3" "-e arithmetic"

# --- exit(N) propagates N ---
"$BIN" -e 'exit(7)' ; rc=$?
check "$rc" "7" "exit(7) propagates"

# --- exit() defaults to 0 ---
"$BIN" -e 'exit()' ; rc=$?
check "$rc" "0" "exit() default"

# --- uncaught throw → non-zero exit, stack on stderr ---
"$BIN" -e 'throw new Error("boom")' 1>/dev/null 2>/tmp/qorejs-err.out
rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: uncaught throw exited 0"; fails=$((fails+1)); }
grep -q "boom" /tmp/qorejs-err.out || { echo "FAIL: stderr missing 'boom'"; fails=$((fails+1)); }

# --- syntax error → non-zero exit ---
"$BIN" -e 'this is not valid js {{{' >/dev/null 2>/dev/null
rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: syntax error exited 0"; fails=$((fails+1)); }

# --- shebang strip: a file starting with `#!` evaluates without
#     a syntax error (and reports correct line numbers — checked
#     by triggering an error on line 3 and looking for ':3' in the stack).
tmpf=$(mktemp --suffix=.js)
trap 'rm -f "$tmpf"' EXIT
cat >"$tmpf" <<'JS'
#!/usr/bin/env qorejs
// line 2
throw new Error("from-line-3");
JS
"$BIN" "$tmpf" 1>/dev/null 2>/tmp/qorejs-shebang.err
rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: shebang test should exit non-zero"; fails=$((fails+1)); }
grep -q "from-line-3" /tmp/qorejs-shebang.err || {
    echo "FAIL: shebang test missing error message"; fails=$((fails+1)); }
grep -qE ":3([^0-9]|$)" /tmp/qorejs-shebang.err || {
    echo "FAIL: shebang test should report line 3 in stack:"
    cat /tmp/qorejs-shebang.err
    fails=$((fails+1));
}

# --- missing -e argument errors out ---
"$BIN" -e >/dev/null 2>/dev/null
rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: bare -e should error"; fails=$((fails+1)); }

# --- exit() sticky: first call wins, subsequent calls are no-ops ---
"$BIN" -e 'exit(1); exit(0)' ; rc=$?
check "$rc" "1" "exit sticky: first call wins"

# --- exit() stays DEFERRED (only QCommandLineParser.process() hard-exits):
#     code after exit() still runs. Locks the distinction from hard-exit
#     (plans/done/015-hard-exit.md). ---
out=$("$BIN" -e 'exit(0); console.log("after-exit")')
check "$out" "after-exit" "exit() is deferred (body still runs)"

# --- Qt.* namespace live in -e mode (AC #5) ---
out=$("$BIN" -e 'console.log(Qt.formatDateTime(new Date(2024,0,15), "yyyy-MM-dd"))')
check "$out" "2024-01-15" "Qt.formatDateTime"

# --- exit() rejects non-finite / non-number codes loudly (no silent 0) ---
"$BIN" -e 'exit("done")' >/dev/null 2>/tmp/qorejs-exit-bad.err
rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: exit(string) should be non-zero"; fails=$((fails+1)); }
grep -qi "TypeError" /tmp/qorejs-exit-bad.err || {
    echo "FAIL: exit(string) should throw TypeError"; fails=$((fails+1)); }

"$BIN" -e 'exit(NaN)' >/dev/null 2>/dev/null ; rc=$?
[[ "$rc" -ne 0 ]] || { echo "FAIL: exit(NaN) should be non-zero"; fails=$((fails+1)); }

# --- -e mode globals: __filename is the literal '<eval>' (not joined with cwd). ---
out=$("$BIN" -e 'console.log(__filename)')
check "$out" "<eval>" "-e __filename"

# --- -e mode __dirname is cwd (so require('./foo') works in -e). ---
out=$(cd /tmp && "$BIN" -e 'console.log(__dirname)')
check "$out" "/tmp" "-e __dirname"

# --- setTimeout forwards extra args to the callback (Node/browser semantics). ---
out=$("$BIN" -e 'setTimeout(function(a,b,c){ console.log(a,b,c); exit(0); }, 5, "x", "y", "z")')
check "$out" "x y z" "setTimeout extra args forwarded"

# --- JSON parse errors propagate (not cached as broken module). ---
badjson=$(mktemp --suffix=.json)
echo "{ not valid" > "$badjson"
script=$(mktemp --suffix=.js)
cat >"$script" <<JS
var threw = 0;
try { require("$badjson"); } catch (e) { threw++; }
try { require("$badjson"); } catch (e) { threw++; }
if (threw !== 2) { console.error("FAIL: threw =", threw); exit(1); }
console.log("OK: json parse error not cached");
exit(0);
JS
"$BIN" "$script" >/tmp/qorejs-json.out 2>&1 ; rc=$?
check "$rc" "0" "JSON parse error rethrows each time"
grep -q "OK: json parse error not cached" /tmp/qorejs-json.out || {
    echo "FAIL: JSON cache test output missing"; cat /tmp/qorejs-json.out; fails=$((fails+1)); }
rm -f "$badjson" "$script"

if (( fails > 0 )); then
    echo "$fails CLI check(s) failed."
    exit 1
fi
echo "OK: cli"
