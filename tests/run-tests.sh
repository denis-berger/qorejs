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
# Directory holding the dlopen'd Qore.* binding plugins (build/qml/Qore/<Name>).
PLUGIN_DIR="$(cd "$(dirname "$BIN")" && pwd)/qml/Qore"

run_script() {
    local t="$1"
    echo "== $t"
    # `// requires: serial network` — skip (don't fail) when an optional binding
    # plugin isn't present in this build. The lowercase require name maps to the
    # on-disk Qore/<Name> dir case-insensitively (matched in the loop below), so
    # acronyms like dbus -> DBus resolve without a hard-coded mapping.
    local reqs
    reqs=$(head -5 "$t" | sed -n 's|^[[:space:]]*//[[:space:]]*requires:[[:space:]]*||p' | head -1)
    local r
    for r in $reqs; do
        # The on-disk plugin dir matches the QML URI capitalization (Network,
        # Sql, DBus, Serial), which isn't a simple first-letter upcase of the
        # lowercase require name (DBus is an acronym), so match case-insensitively.
        local found=""
        local d b
        for d in "$PLUGIN_DIR"/*/; do
            b=$(basename "$d")
            # qmldir = a QML-module plugin; libqore-<name>.so = a require-only
            # shim (qore:lognet), same fallback as native-bindings.cpp.
            if [[ "${b,,}" == "${r,,}" && ( -f "$d/qmldir" || -f "$d/libqore-${r,,}.so" ) ]]; then
                found=1
                break
            fi
        done
        if [[ -z "$found" ]]; then
            echo "SKIP: $t (binding '$r' not built)"
            return
        fi
    done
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
