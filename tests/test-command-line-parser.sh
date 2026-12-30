#!/usr/bin/env bash
# QCommandLineParser.process(): --help and --version print to stdout and exit with 0, a mistake
# goes to stderr and exits with 1. The parsing itself: test-command-line-parser.js.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
fails=0
check() { if [[ "$1" != "$2" ]]; then echo "FAIL: $3: got '$1', want '$2'"; fails=$((fails+1)); fi; }

# process() ends the script at once (plans/done/015-hard-exit.md), so exit(0) runs only when there
# was nothing to print.
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fix=$tmp/fix.js
leakfix=$tmp/leak.js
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
"$BIN" "$fix" --help >"$tmp/help.out" 2>"$tmp/help.err"; rc=$?
check "$rc" "0" "--help exit code"
grep -q "^Usage:" "$tmp/help.out" || { echo "FAIL: --help missing Usage line"; fails=$((fails+1)); }
grep -q "a demo CLI" "$tmp/help.out" || { echo "FAIL: --help missing description"; fails=$((fails+1)); }

# --- --version: exit 0, version string (from CMake VERSION) on stdout ---
"$BIN" "$fix" --version >"$tmp/ver.out" 2>/dev/null; rc=$?
check "$rc" "0" "--version exit code"
check "$(cat "$tmp/ver.out")" "$ver" "--version stdout"

# --- unknown option: exit 1, error on stderr ---
"$BIN" "$fix" --bogus >/dev/null 2>"$tmp/err.err"; rc=$?
check "$rc" "1" "bad flag exit code"
grep -qi "bogus" "$tmp/err.err" || { echo "FAIL: bad flag stderr missing the option name"; fails=$((fails+1)); }

# --- normal run: exit 0, no error ---
"$BIN" "$fix" --name Alice input.txt >/dev/null 2>"$tmp/ok.err"; rc=$?
check "$rc" "0" "normal run exit code"
[[ ! -s "$tmp/ok.err" ]] || { echo "FAIL: normal run wrote to stderr:"; cat "$tmp/ok.err"; fails=$((fails+1)); }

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
"$BIN" "$leakfix" --help >"$tmp/leak-help.out" 2>"$tmp/leak-help.err"; rc=$?
check "$rc" "0" "hard-exit --help exit code"
grep -q "^Usage:" "$tmp/leak-help.out" || { echo "FAIL: hard-exit --help missing Usage"; fails=$((fails+1)); }
if grep -q "LEAKED-AFTER-PROCESS" "$tmp/leak-help.out" "$tmp/leak-help.err"; then
    echo "FAIL: hard-exit --help leaked the script body"; fails=$((fails+1));
fi

# parse error: terminal — error on stderr, no leaked body, exit 1.
"$BIN" "$leakfix" --bogus >"$tmp/leak-err.out" 2>"$tmp/leak-err.err"; rc=$?
check "$rc" "1" "hard-exit bad flag exit code"
if grep -q "LEAKED-AFTER-PROCESS" "$tmp/leak-err.out" "$tmp/leak-err.err"; then
    echo "FAIL: hard-exit bad flag leaked the script body"; fails=$((fails+1));
fi

# --version: terminal too — version on stdout, no leaked body, exit 0.
"$BIN" "$leakfix" --version >"$tmp/leak-ver.out" 2>"$tmp/leak-ver.err"; rc=$?
check "$rc" "0" "hard-exit --version exit code"
if grep -q "LEAKED-AFTER-PROCESS" "$tmp/leak-ver.out" "$tmp/leak-ver.err"; then
    echo "FAIL: hard-exit --version leaked the script body"; fails=$((fails+1));
fi

if (( fails > 0 )); then
    echo "$fails command-line-parser check(s) failed."
    exit 1
fi
echo "OK: command-line-parser"
