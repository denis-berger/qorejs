#!/usr/bin/env bash
# A character of two bytes arrives as one, in lastText.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-utf8.qml")
app.send("é".encode())
app.finish("UTF8_OK")
PY
