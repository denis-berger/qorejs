#!/usr/bin/env bash
# Shift-Tab moves the focus back.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-shift-tab.qml")
app.send(TAB, TAB, b"\x1b[Z", ENTER)
app.finish("C:0;B:1")
PY
