#!/usr/bin/env bash
# QCommandLineParser auto-help behavior of process(argv): --help/--version
# print to stdout and exit 0; a parse error prints to stderr and exits 1.
# Bash-driven because the assertions are about exit codes + stdout/stderr, not
# "exit 0". Parsing correctness (isSet/value/positionalArguments) is covered by
# tests/test-command-line-parser.js.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
fails=0
check() { if [[ "$1" != "$2" ]]; then echo "FAIL: $3: got '$1', want '$2'"; fails=$((fails+1)); fi; }

# Fixture: process(argv) then exit(0). process() is now terminal (hard-exit —
# plans/done/015-hard-exit.md), so on --help/--version/a parse error it aborts the
# script body before exit(0) runs; on a clean parse exit(0) still runs. A
# separate fixture below (the "leakfix") asserts code AFTER process() no longer
# leaks.
fix=$(mktemp --suffix=.js)
leakfix=$(mktemp --suffix=.js)
trap 'rm -f "$fix" "$leakfix"' EXIT
cat >"$fix" <<'JS'
#!/usr/bin/env qorejs
var p = new QCommandLineParser();
p.setApplicationDescription("a demo CLI");
p.addHelpOption();
p.addVersionOption();
p.addOption(new QCommandLineOption(["n", "name"], "your name", "text"));
p.addPositionalArgument("file", "input file");
p.process(argv);
exit(0);
JS

ver=$(sed -n 's/^[[:space:]]*VERSION[[:space:]]\+\([0-9][0-9.]*\).*/\1/p' \
      "$(dirname "$0")/../CMakeLists.txt" | head -1)

# --- --help: exit 0, Usage + description on stdout ---
"$BIN" "$fix" --help >/tmp/clp-help.out 2>/tmp/clp-help.err; rc=$?
check "$rc" "0" "--help exit code"
grep -q "^Usage:" /tmp/clp-help.out || { echo "FAIL: --help missing Usage line"; fails=$((fails+1)); }
grep -q "a demo CLI" /tmp/clp-help.out || { echo "FAIL: --help missing description"; fails=$((fails+1)); }

# --- --version: exit 0, version string (from CMake VERSION) on stdout ---
"$BIN" "$fix" --version >/tmp/clp-ver.out 2>/dev/null; rc=$?
check "$rc" "0" "--version exit code"
check "$(cat /tmp/clp-ver.out)" "$ver" "--version stdout"

# --- unknown option: exit 1, error on stderr ---
"$BIN" "$fix" --bogus >/dev/null 2>/tmp/clp-err.err; rc=$?
check "$rc" "1" "bad flag exit code"
grep -qi "bogus" /tmp/clp-err.err || { echo "FAIL: bad flag stderr missing the option name"; fails=$((fails+1)); }

# --- normal run: exit 0, no error ---
"$BIN" "$fix" --name Alice input.txt >/dev/null 2>/tmp/clp-ok.err; rc=$?
check "$rc" "0" "normal run exit code"
[[ ! -s /tmp/clp-ok.err ]] || { echo "FAIL: normal run wrote to stderr:"; cat /tmp/clp-ok.err; fails=$((fails+1)); }

# --- hard-exit (plans/done/015-hard-exit.md): process() is terminal — code AFTER it
#     must NOT run on --help/--version/a parse error. Previously the deferred
#     exit() leaked the script body. ---
cat >"$leakfix" <<'JS'
var p = new QCommandLineParser();
p.addHelpOption();
p.addVersionOption();
p.process(argv);
// MUST NOT print: a hard exit aborts the script body synchronously.
console.log("LEAKED-AFTER-PROCESS");
JS

# --help: terminal — Usage on stdout, no leaked body, exit 0.
"$BIN" "$leakfix" --help >/tmp/clp-leak-help.out 2>/tmp/clp-leak-help.err; rc=$?
check "$rc" "0" "hard-exit --help exit code"
grep -q "^Usage:" /tmp/clp-leak-help.out || { echo "FAIL: hard-exit --help missing Usage"; fails=$((fails+1)); }
if grep -q "LEAKED-AFTER-PROCESS" /tmp/clp-leak-help.out /tmp/clp-leak-help.err; then
    echo "FAIL: hard-exit --help leaked the script body"; fails=$((fails+1));
fi

# parse error: terminal — error on stderr, no leaked body, exit 1.
"$BIN" "$leakfix" --bogus >/tmp/clp-leak-err.out 2>/tmp/clp-leak-err.err; rc=$?
check "$rc" "1" "hard-exit bad flag exit code"
if grep -q "LEAKED-AFTER-PROCESS" /tmp/clp-leak-err.out /tmp/clp-leak-err.err; then
    echo "FAIL: hard-exit bad flag leaked the script body"; fails=$((fails+1));
fi

# --version: terminal too — version on stdout, no leaked body, exit 0.
"$BIN" "$leakfix" --version >/tmp/clp-leak-ver.out 2>/tmp/clp-leak-ver.err; rc=$?
check "$rc" "0" "hard-exit --version exit code"
if grep -q "LEAKED-AFTER-PROCESS" /tmp/clp-leak-ver.out /tmp/clp-leak-ver.err; then
    echo "FAIL: hard-exit --version leaked the script body"; fails=$((fails+1));
fi

if (( fails > 0 )); then
    echo "$fails command-line-parser check(s) failed."
    exit 1
fi
echo "OK: command-line-parser"
