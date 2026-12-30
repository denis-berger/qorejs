#!/usr/bin/env qorejs
// Types into a Tui Screen and prints what it shows, without a terminal: for tests and demos.
//
//   qorejs examples/tui-replay.js
//
// QOREJS_TTY=buffer makes a Screen draw into memory. It has to be set before the Screen is made.

Sys.setenv("QOREJS_TTY", "buffer");

var comp = Qt.createComponent("file://" + __dirname + "/tui-replay.qml");
if (comp.status === 3 /* Error */)
    throw new Error("tui-replay.qml: " + comp.errorString());
var ui = comp.createObject(null);

function snap(label) {
    print("--- " + label + " ---");
    print(ui.inspect());
}

// 50 ms: the Screen draws in the next turn of the event loop.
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
