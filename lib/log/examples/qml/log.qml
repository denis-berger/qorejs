#!/usr/bin/env qorejs
// The `Log` QML module from any QML host — stock `qml`, qoreml, qorejs:
//   qml -I <prefix>/lib/qt6/qml lib/log/examples/qml/log.qml
// Versionless imports per the repo convention.
import QtQml
import Log

QtObject {
    Component.onCompleted: {
        const net = Log.get("net")
        net.inf("started from QML")
        Log.setRules("net.debug=true")
        net.dbg(() => "debug detail from QML")
        net.wrn("low battery")
        Qt.exit(0)   // QML-safe exit (no JS `exit()` global under qoreml)
    }
}
