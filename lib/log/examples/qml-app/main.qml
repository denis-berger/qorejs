import QtQml
import Log

QtObject {
    property bool sawCpp: false

    Component.onCompleted: {
        const ui = Log.get("ui")
        ui.inf("hello from QML")
        sawCpp = Log.history().some(r => r.category === "core" && r.msg === "hello from C++")
    }
}
