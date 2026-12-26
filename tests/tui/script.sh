# Sourced by the tests that run a program on a terminal of its own, with script(1):
#
#   . ./script.sh
#   out=$(script -qc "$BIN fixtures/x.qml" /dev/null 2>&1)
#
# The program has to exit with 0, whatever it printed: a crash after the last line would
# pass otherwise. Where another code is right, call `command script`.
command -v script >/dev/null || { echo "SKIP: no script(1)"; exit 0; }
exec 9>&2       # what the test itself prints to, also in $(... 2>&1)

script() {
    command script -e "$@"
    local code=$?
    [ "$code" = 0 ] && return
    echo "FAIL: exit code $code: script $*" >&9
    kill $$         # also out of $(...)
}
