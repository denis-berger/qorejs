#!/usr/bin/env bash
# The arrow keys move the focus in an InlineRegion too.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-arrow-inline.qml")
app.send(RIGHT, ENTER)
app.finish("ARROW_INLINE_OK")
PY
