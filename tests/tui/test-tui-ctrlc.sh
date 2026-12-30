#!/usr/bin/env bash
# Ctrl-C ends the process with 0. In raw mode it is a byte on stdin, not a SIGINT.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-ctrlc.qml")
app.send(CTRL_C)
app.finish()
PY
