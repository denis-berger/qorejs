#!/usr/bin/env bash
# The test suite: every test-*.{js,mjs,qml,sh} in tests/ and one folder below. A test passes
# by exiting with 0.
#
#   tests/run-tests.sh [-j jobs] [-t seconds] [-v] [name...]
#
#   name  run only the tests whose path contains it
#   -j    how many at a time (default: one per processor, at most 8)
#   -t    stop a test that takes longer; it has failed (default: 180)
#   -v    show what every test prints, not only the failed ones
#
# $QOREJS_BIN is the binary to test (default: build/qorejs). In the first five lines of a
# test, after // or #:
#   args: ...       arguments, for a test that is not a shell script
#   requires: ...   the Qore.<Name> plugins it needs; skipped in a build without one. With dbus it
#                   gets a session bus of its own
set -u
cd "$(dirname "$0")" || exit 1

# Without a UTF-8 locale, as in a bare container, Qt warns on stderr and Tui draws in ASCII.
[[ $(locale charmap 2>/dev/null) == UTF-8 ]] || export LC_ALL=C.UTF-8

directive() {   # directive <name> <test>
    head -5 "$2" | sed -nE "s%^[[:space:]]*(//|#)[[:space:]]*$1:[[:space:]]*%%p" | head -1
}

# The first of the plugins <test> needs that this build does not have. The folder is named as
# in QML (DBus), the plugin in require() is not (dbus).
missing_plugin() {
    local name dir
    for name in $(directive requires "$1"); do
        for dir in "$(dirname "$QOREJS_BIN")"/qml/Qore/*/; do
            dir=$(basename "$dir")
            [[ ${dir,,} == "$name" ]] && continue 2
        done
        echo "$name"
        return
    done
}

# As a job with a process group of its own, which Ctrl-C does not reach: pass it on.
limited() {
    set -m
    timeout -k 5 "$LIMIT" "$@" </dev/null &
    trap 'kill %1; exit 130' INT TERM
    wait %1
}

run_one() {     # its output to a file in $OUT, what became of it to $OUT/results
    local test=$1 log missing code=0 start=${EPOCHREALTIME//[^0-9]/} result bus=()
    log=$OUT/$(tr / _ <<<"${test#./}").log
    missing=$(missing_plugin "$test")
    if [[ " $(directive requires "$test") " == *" dbus "* ]] && command -v dbus-run-session >/dev/null; then
        bus=(dbus-run-session --)
    fi
    if [[ -n $missing ]]; then
        echo "SKIP: no $missing in this build" >"$log"
    elif [[ $test == *.sh ]]; then
        limited "${bus[@]}" bash "$test" >"$log" 2>&1 || code=$?
    else
        # shellcheck disable=SC2046 # several arguments
        limited "${bus[@]}" "$QOREJS_BIN" "$test" $(directive args "$test") >"$log" 2>&1 || code=$?
    fi
    if ((code == 124 || code == 137)); then result="FAIL took longer than $LIMIT s"
    elif ((code)); then result="FAIL exit code $code"
    elif grep -q '^SKIP' "$log"; then result="SKIP $(sed -n 's/^SKIP[: ]*//p' "$log" | head -1)"
    else result=ok; fi
    start=$(((${EPOCHREALTIME//[^0-9]/} - start) / 100000))
    echo "$test $result" >>"$OUT/results"
    {
        flock 9
        printf '%-4s %s (%d.%d s)%s\n' "${result%% *}" "${test#./}" $((start / 10)) $((start % 10)) \
            "$([[ $result == *' '* ]] && echo ": ${result#* }")"
        if [[ -n $VERBOSE || $result == FAIL* ]]; then sed 's/^/    /' "$log"; fi
    } 9>"$OUT/lock"
}

if [[ ${1:-} == --one ]]; then      # from xargs below
    run_one "$2"
    exit 0
fi

jobs=$(nproc)
((jobs > 8)) && jobs=8
LIMIT=180 VERBOSE=
while getopts j:t:vh option; do
    case $option in
        j) jobs=$OPTARG ;;
        t) LIMIT=$OPTARG ;;
        v) VERBOSE=1 ;;
        *) sed -n '2,/^set /{/^#/s/^# \{0,1\}//p}' run-tests.sh; [[ $option == h ]]; exit $((2 * $?)) ;;
    esac
done
shift $((OPTIND - 1))

# Absolute: the tests in tui/ change to their own folder.
QOREJS_BIN=$(realpath "${QOREJS_BIN:-../build/qorejs}")
if [[ ! -x $QOREJS_BIN ]]; then
    echo "no qorejs at $QOREJS_BIN; build first" >&2
    exit 1
fi
OUT=$(mktemp -d) || exit 1
trap 'rm -rf "$OUT"' EXIT
trap 'exit 130' INT TERM
export QOREJS_BIN OUT LIMIT VERBOSE

wanted=$(find . -maxdepth 2 \( -name 'test-*.js' -o -name 'test-*.mjs' -o -name 'test-*.qml' \
    -o -name 'test-*.sh' \) | sort)
if (($#)); then wanted=$(grep -F "$(printf '%s\n' "$@")" <<<"$wanted"); fi
if [[ -z $wanted ]]; then
    echo "no such test" >&2
    exit 1
fi
xargs -P "$jobs" -n 1 bash ./run-tests.sh --one <<<"$wanted"

list() {    # list <result> <title>
    local found
    found=$(sed -n "s/^\.\/\([^ ]*\) $1 /  \1: /p" "$OUT/results" | sort)
    [[ -n $found ]] && printf '\n%s\n%s\n' "$2" "$found"
}
list SKIP "Skipped, wholly or in part:"
list FAIL "Failed:"
count=$(wc -l <<<"$wanted") failed=$(grep -c '^[^ ]* FAIL ' "$OUT/results")
printf '\n%d tests: %d failed, %d skipped\n' "$count" "$failed" "$(grep -c '^[^ ]* SKIP ' "$OUT/results")"
((failed == 0 && $(wc -l <"$OUT/results") == count))
