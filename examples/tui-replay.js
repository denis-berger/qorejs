#!/usr/bin/env qorejs
// Self-driving TUI. A plain JS script loads a Tui Screen, scripts keystrokes at
// it through the Screen's tty test hooks, and prints the rendered cell grid
// (Screen.inspect()) at each step — no terminal and no human at a keyboard.
//
// This is the JS→QML "createComponent/createObject" seam (same one
// examples/tui-dialog.js uses for a modal) plus the ttySendInput / inspect()
// test hooks. It proves the engine can pilot its own UI unattended — useful for
// deterministic UI demos, regression gifs, and (with assertions) headless tests.
//
// BufferAnsiTty must be the endpoint: it captures rendered frames (so nothing
// hits fd 1) and wires scripted input. The Screen ctor picks it from
// QOREJS_TTY=buffer, so we set that in our own process before creating the
// Screen (Sys.setenv → qputenv → the ctor's qgetenv sees it). Either run with
// the env preset…
//
//   QOREJS_TTY=buffer qorejs examples/tui-replay.js
//
// …or just `qorejs examples/tui-replay.js` (it sets the env itself).

Sys.setenv("QOREJS_TTY", "buffer");

var comp = Qt.createComponent("file://" + __dirname + "/tui-replay.qml");
if (comp.status === 3 /* Error */)
    throw new Error("tui-replay.qml: " + comp.errorString());
var ui = comp.createObject(null);

function snap(label) {
    print("--- " + label + " ---");
    print(ui.inspect());
}

// Note (V4, quirk #2): no async/await — setTimeout/.then chains only. The
// 50 ms yields let scheduleRender's singleShot(0) flush a frame before we read
// the cell grid.
setTimeout(function () {
    snap("initial (empty input)");
    ui.ttySendInput("qore");   // one feed, many bytes — KeyParser splits them
    setTimeout(function () {
        snap("after typing 'qore'");
        ui.ttySendInput("js!");
        setTimeout(function () {
            snap("after typing 'js!' (now 'qorejs!')");
            exit(0);
        }, 50);
    }, 50);
}, 50);
