// `Remote` without a network: always connected. With it an app is the same for a device here
// and one elsewhere; only the module `Device` differs.
pragma Singleton
import QtQml

QtObject {
    readonly property bool connected: true
    signal disconnected()
    signal interfaceChanged()
    // As in lib/device-remote.qml.
    readonly property string state: "connected"
    readonly property string transport: "local"
    readonly property string endpoint: ""
    readonly property var link: ({})
    readonly property string lastError: ""
    readonly property real since: Date.now()
    readonly property int attempts: 0
    property bool autoReconnect: false
    property int reconnectDelay: 250
    property int reconnectInterval: 3000
    function requestPhy(want) { return Promise.reject(new Error("not a BLE link")); }

    // Nothing to connect to.
    function reconnect() {}
}
