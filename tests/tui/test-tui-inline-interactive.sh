#!/usr/bin/env bash
# Typing into an Input of an InlineRegion.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-inline-interactive.qml")
app.send(b"hi", ENTER, ESCAPE)
app.finish("INLINE_INTERACTIVE_OK")
PY
