#!/usr/bin/env bash
# SelectionList: Space toggles the row of the cursor, which moves by itself.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-selectionlist.qml")
app.send(b" ", DOWN, DOWN, b" ", b"d")
app.finish("SELLIST_OK")
PY
