// The device-settings object behind /config/device (examples/wui/admin-tree.js).
// Plain properties with their auto NOTIFY signals are all cli.qobject needs:
// `set` writes them, and a write from ANYWHERE (another front-end, a Timer, a
// D-Bus handler) is pushed to every open view through core.subscribe.
// A type file (CapitalCase) so both hosts can make one: cli-admin.qml declares
// `AdminDevice {}`, examples/cli-admin.js uses Qt.createComponent.
import QtQml

QtObject {
    property string hostname: "box-1"
    property bool ntp: true
    property int brightness: 60
}
