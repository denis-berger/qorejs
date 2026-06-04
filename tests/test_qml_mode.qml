#!/usr/bin/env qorejs
import QtQml 2.15

QtObject {
    Component.onCompleted: {
        if (Qt.platform.os.length === 0) { console.error("FAIL: no os"); exit(1); }
        console.log("OK: qml mode")
        exit(0)
    }
}
