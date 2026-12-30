#!/usr/bin/env bash
# Typing into an Input, Enter accepts.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-input-type.qml")
app.send(b"hi", ENTER)
app.finish("INPUT_TYPE_OK")
PY
