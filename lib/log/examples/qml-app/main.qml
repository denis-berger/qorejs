import QtQml
import Log

// The QML half of qorelog-qml-app: logs through the `Log` singleton, then
// reads the history ring — which also holds what C++ logged before loading us.
QtObject {
    property bool sawCpp: false

    Component.onCompleted: {
        const ui = Log.get("ui")
        ui.inf("hello from QML")
        sawCpp = Log.history().some(r => r.category === "core" && r.msg === "hello from C++")
    }
}
