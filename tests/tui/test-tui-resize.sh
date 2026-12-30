#!/usr/bin/env bash
# A terminal that gets another size: the Screen has it, and emits `resized`.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-resize.qml", ready="ROWS:24")
app.resize(60, 20)
app.finish("COLS:80", "RESIZED:60x20")
PY
