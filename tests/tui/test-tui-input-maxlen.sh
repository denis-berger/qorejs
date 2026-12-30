#!/usr/bin/env bash
# An Input takes no more than maximumLength characters.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-input-maxlen.qml")
app.send(b"abcd", ENTER)
app.finish("INPUT_MAXLEN_OK")
PY
