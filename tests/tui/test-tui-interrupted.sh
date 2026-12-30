#!/usr/bin/env bash
# Ctrl-C emits `interrupted`.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-interrupted.qml")
app.send(CTRL_C)
app.finish()
PY
