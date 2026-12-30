#!/usr/bin/env bash
# A Repeater whose model grows from 2 to 4 ("g").
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-repeater-update.qml")
app.send(b"g", ENTER)
app.finish("COUNT:4", "Header", "d0", "d1", "d2", "d3", "Footer")
PY
