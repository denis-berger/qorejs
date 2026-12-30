#!/usr/bin/env bash
# Backspace in an Input.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-input-edit.qml")
app.send(b"abc", b"\x7f\x7f\x7f", b"xyz", ENTER)
app.finish("INPUT_EDIT_OK")
PY
