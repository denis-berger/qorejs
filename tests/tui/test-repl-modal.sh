#!/usr/bin/env bash
# `tui.open(url, props)` at the prompt of `qorejs -i`: the modal takes the terminal, its done()
# settles the promise, and the prompt is back and works. A component that does not load and a
# second open() are refused.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *

MODAL = os.path.abspath("fixtures/repl-modal.qml").encode()

app = Program("-i", ready="> ")
# In two pieces, or the echo of the line would be taken for what it prints.
app.send(b'tui.open("%s").then(function(r){ console.log("PIC" + "KED " + r) })\r' % MODAL)
app.wait("MODAL READY")
app.check(b"\x1b[?1049h" in app.raw, "the modal is not on the alternate screen")
app.send(b"a")
app.wait("PICKED alpha")
app.check(b"\x1b[?1049l" in app.raw, "the alternate screen is still there")
app.send(b"1+1\r")
app.wait(re.compile(r"\b2\b"))
app.send(b'tui.open("no-such.qml").then(null, function(e){ console.log("REJ" + "ECT1 " + e) })\r')
app.wait("REJECT1")
app.send(b'tui.open("%s"); tui.open("%s").then(null, function(e){ console.log("REJ" + "ECT2 " + e) })\r'
         % (MODAL, MODAL))
app.wait("MODAL READY")
app.send(ESCAPE)
app.wait("REJECT2")         # held back while the modal had the terminal
app.send(b".exit\r", pause=0.3)
app.finish()
PY
