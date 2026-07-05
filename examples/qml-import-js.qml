#!/usr/bin/env qorejs
// QML importing a plain JavaScript file — the standard QML `.import` mechanic
// (`import "file.js" as Alias`). qorejs loads .qml documents from a real file://
// URL, so relative JS-resource resolution works exactly as in any QML host.
//
// Runs under the lean host too:  QT_QPA_PLATFORM=offscreen qoreml examples/qml-import-js.qml
//
// The work is driven from a zero-interval Timer rather than Component.onCompleted
// so the terminating Qt.exit(0) fires AFTER the event loop is running — under a
// bare host (qoreml) an exit issued during component creation is a no-op (the
// loop hasn't started yet), so the process would otherwise hang.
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
