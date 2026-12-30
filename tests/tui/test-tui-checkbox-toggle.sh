#!/usr/bin/env bash
# Space toggles a Checkbox and emits toggled() once.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-checkbox-toggle.qml")
app.send(b" ")
app.finish("TOGGLE_OK")
PY
