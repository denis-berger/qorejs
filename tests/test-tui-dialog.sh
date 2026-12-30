#!/usr/bin/env bash
# examples/tui-dialog.js: a script opens a modal dialog, awaits the answer and opens a second
# one, which needs the first Screen to be gone.
. "$(dirname "$0")/helpers/pty.sh" <<'PY'
from terminal import *
app = Program("../examples/tui-dialog.js", ready="Delete the file")
app.send(ENTER)                 # OK
app.wait("Really quit")
app.send(TAB, ENTER, pause=0.2) # Cancel
app.finish("first answer: true", "second answer: false")
PY
