#!/usr/bin/env bash
# Ctrl-C in the line CLI (cli.runTui): it drops what is typed or ends a modal, and ends the
# session only on an empty line. Needs a terminal: a headless one does not show that the Screen
# itself ends the process unless `quitOnInterrupt` is false.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
import tempfile
from terminal import *

work = tempfile.TemporaryDirectory()
with open(work.name + "/modal.qml", "w") as f:
    f.write("import Tui\nVbox { signal done(var result); Input { focus: true } }\n")
with open(work.name + "/cli.js", "w") as f:
    f.write('''
var cli = require("%s");
var tree = cli.tree({ a: cli.resource({ schema: { name: "string" }, backend: cli.array([]), verbs: [
    cli.verb("modal", function () {
        tree.openModal("file://" + __dirname + "/modal.qml")
            .catch(function (e) { screen.log("modal ended"); });
    }, [])] }) });
var screen = cli.runTui(tree);
''' % os.path.abspath("../../lib/cli"))

app = Program(work.name + "/cli.js", ready="[cli] />")

def step(keys, text, pause=0.1):
    app.send(keys, pause=pause)
    app.wait(text)

step(b"/a add name=lost", "name=lost")
step(CTRL_C, "name=lost^C")
step(b"/a add name=kept\r", "kept")
step(b"/a modal\r", "/a modal")
step(CTRL_C, "modal ended", pause=0.5)      # the modal comes up in the next turns
step(b"js\r", "js] />")                     # the "[" was there already
step(b"function f() {\r", "... ")
step(CTRL_C, "^C")
step(b"6 * 111\r", "666")                   # not a line of the block
step(b".exit\r", "cli] />")
step(b"/a add name=after\r", "after")
app.send(CTRL_C)
app.finish()
PY
