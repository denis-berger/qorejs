#!/usr/bin/env bash
# A click on a row of a Table selects it.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-table.qml", ready="charlie")
app.send(click(3, 3))
app.finish("TABLE_ROW_1")
PY
