#!/usr/bin/env bash
# The REPL (`qorejs -i`) on a terminal: a block over several lines, Ctrl-U, Tab, Ctrl-R, Ctrl-C
# and Ctrl-D, and the history file. test-repl.sh has it without a terminal.
. "$(dirname "$0")/helpers/pty.sh" <<'PY'
import tempfile
from terminal import *

home = tempfile.TemporaryDirectory()
os.environ["HOME"] = home.name
modal = home.name + "/modal.qml"
with open(modal, "w") as f:
    f.write("import Tui\nVbox { signal done(var result); Input { focus: true } }\n")

CTRL_U, CTRL_R = b"\x15", b"\x12"
app = Program("-i", ready="> ")
app.send(b"1+1\r", b"function f(){\r", b"return 42\r", b"}\r", b"f()\r",
         b"111", CTRL_U, b"333+333\r",
         b"cons", TAB, ENTER,
         b"zeta = 1\r", CTRL_R, b"zeta", ENTER, ENTER,      # the first takes it, the second runs it
         # Ctrl-C drops a line, a block and a search and ends a modal, but not the session.
         b"lost", CTRL_C, b"7*60\r",
         b"function g(){\r", CTRL_C, b"5*111\r",
         CTRL_R, b"zeta", CTRL_C, b"8*111\r",
         b"tui.open('file://%s').catch(e => print('modal ' + e)); 0\r" % modal.encode(),
         CTRL_C, b"9*111\r",
         CTRL_D, pause=0.3)
app.finish("42", "... ", "666", "> console", "lost^C", "420", "555", "888",
           "modal tui.open: interrupted", "999")
app.check("111333" not in app.text, "Ctrl-U")       # with it the sum has a 666 as well
app.check("lost7*60" not in app.text, "Ctrl-C")
app.check(app.text.count("zeta = 1") >= 2, "Ctrl-R")
with open(home.name + "/.config/qorejs/history") as f:
    app.check('"f()"' in f.read(), "history")
PY
