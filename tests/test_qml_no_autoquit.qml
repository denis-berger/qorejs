#!/usr/bin/env qorejs
// Regression: in QML mode, declarative async (Timer, signal handlers,
// property bindings) is invisible to EventTracker. Auto-quit must NOT fire
// after Component.onCompleted returns — otherwise this Timer never ticks.
import QtQml 2.15

QtObject {
    property int fired: 0
    property Timer t: Timer {
        interval: 50
        repeat: false
        running: true
        onTriggered: {
            // If auto-quit had kicked in, we'd never reach here.
            console.log("OK: qml no-autoquit")
            exit(0)
        }
    }
    Component.onCompleted: {
        // Intentionally do NOT call exit() here — let the Timer drive exit.
    }
}
