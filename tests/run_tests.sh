#!/usr/bin/env bash
set -u
cd "$(dirname "$0")"
BIN="${DOSJS_BIN:-../build/dosjs}"
if [[ ! -x "$BIN" ]]; then
    echo "dosjs binary not found at $BIN; build first." >&2
    exit 1
fi
# Resolve to an absolute path: subdir tests (tui/) cd into their own directory
# and re-derive BIN from DOSJS_BIN, so a relative path would break for them.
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
    if ! "$BIN" "$t" $extra; then
        echo "FAIL: $t"
        fail=$((fail+1))
    fi
}

while IFS= read -r t; do
    run_script "$t"
done < <(find . -maxdepth 2 -name 'test_*.js' -o -name 'test_*.mjs' -o -name 'test_*.qml' | sort)

# Shell-driven tests for CLI surface (exit codes, -e, errors). Each is a
# bash script that exits 0 on success.
while IFS= read -r t; do
    [[ "$t" == "./run_tests.sh" ]] && continue
    echo "== $t"
    if ! DOSJS_BIN="$BIN" bash "$t"; then
        echo "FAIL: $t"
        fail=$((fail+1))
    fi
done < <(find . -maxdepth 2 -name 'test_*.sh' | sort)

if (( fail > 0 )); then
    echo "$fail test(s) failed."
    exit 1
fi
echo "All tests passed."
