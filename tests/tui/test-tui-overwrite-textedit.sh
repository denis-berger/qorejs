#!/usr/bin/env bash
# Insert switches a TextEdit to overwriting.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-overwrite-textedit.qml", ready="abc")
app.send(b"\x1b[2~", b"X")
app.finish("OVERWRITE_TEXTEDIT_OK")
PY
