#!/usr/bin/env bash
# Insert switches an Input to overwriting.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-overwrite-input.qml", ready="abc")
app.send(b"\x1b[2~", b"X")
app.finish("OVERWRITE_INPUT_OK")
PY
