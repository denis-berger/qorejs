#!/usr/bin/env bash
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"
if [[ ! -x "$BIN" ]]; then
    echo "qorejs binary not found at $BIN; build first." >&2
    exit 1
fi
# Resolve to an absolute path: subdir tests (tui/) cd into their own directory
# and re-derive BIN from QOREJS_BIN, so a relative path would break for them.
BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"

fail=0

# Run a script test. If its first 5 lines contain a `// args: ...`
# directive (JS) or `// args: ...` in a QML comment, pass those as
# additional argv. Each test must exit 0.
run_script() {
    local t="$1"
    echo "== $t"
    local extra
    extra=$(head -5 "$t" | sed -n 's|^[[:space:]]*//[[:space:]]*args:[[:space:]]*||p' | head -1)
    # shellcheck disable=SC2086 # word-split intentional
    if ! "$BIN" "$t" $extra </dev/null; then
        echo "FAIL: $t"
        fail=$((fail+1))
    fi
}

# Read the test list from FD 3 (not stdin) so a test that reads stdin can't
# drain the shared list; children get stdin from /dev/null. See the note on
# the shell-test loop below.
while IFS= read -r t <&3; do
    run_script "$t"
done 3< <(find . -maxdepth 2 -name 'test-*.js' -o -name 'test-*.mjs' -o -name 'test-*.qml' | sort)

# Shell-driven tests for CLI surface (exit codes, -e, errors). Each is a
# bash script that exits 0 on success.
#
# Read the test list from FD 3 (not stdin): some tests invoke helpers that
# read stdin (e.g. `script -qc ...`), which would otherwise drain the shared
# process-substitution stream and silently skip every later test. Children
# also get stdin from /dev/null so they can't consume the list.
while IFS= read -r t <&3; do
    [[ "$t" == "./run-tests.sh" ]] && continue
    echo "== $t"
    if ! QOREJS_BIN="$BIN" bash "$t" </dev/null; then
        echo "FAIL: $t"
        fail=$((fail+1))
    fi
done 3< <(find . -maxdepth 2 -name 'test-*.sh' | sort)

if (( fail > 0 )); then
    echo "$fail test(s) failed."
    exit 1
fi
echo "All tests passed."
