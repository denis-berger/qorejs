# Sourced by the tests that type into a program on a terminal of its own. Runs the Python on
# stdin, which has terminal.py at hand, in the folder of the test:
#
#   . "$(dirname "$0")/../helpers/pty.sh" <<'PY'
#   from terminal import *
#   app = Program("fixtures/tui-button-click.qml")
#   app.send(ENTER)
#   app.finish("CLICKED")
#   PY
command -v python3 >/dev/null || { echo "SKIP: no python3"; exit 0; }
helpers=$(realpath "$(dirname "${BASH_SOURCE[0]}")")
cd "$(dirname "$0")" || exit 1
QOREJS_BIN=$(realpath "${QOREJS_BIN:-$helpers/../../build/qorejs}") \
    PYTHONPATH=$helpers PYTHONDONTWRITEBYTECODE=1 python3 - && echo OK
