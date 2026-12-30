#!/usr/bin/env qorejs
// exit() in Component.onCompleted: the event loop does not run yet, and it has to end all the same.
import QtQml

QtObject {
    Component.onCompleted: {
        console.log("OK: qml sync exit")
        exit(0)
    }
}
