#!/usr/bin/env qorejs
//   qml -I <prefix>/lib/qt6/qml log.qml   (or qoreml / qorejs)
import QtQml
import Log

QtObject {
    Component.onCompleted: {
        const net = Log.get("net")
        net.inf("started from QML")
        Log.setRules("net.debug=true")
        net.dbg(() => "debug detail from QML")
        net.wrn("low battery")
        Qt.exit(0)
    }
}
