#!/usr/bin/env qorejs
// A document that imports a JavaScript file, which is relative to it. Runs with qoreml as well.
//
// A Timer of 0 ms calls Qt.exit(): in Component.onCompleted the event loop does not run yet, and
// there Qt.exit() does nothing with qoreml.
import QtQml
import "lib/qml-helpers.js" as H

Timer {
    interval: 0
    running: true
    onTriggered: {
        console.log(H.greeting("qorejs"))
        console.log("128000 bytes is", H.formatBytes(128000))
        Qt.exit(0)
    }
}
