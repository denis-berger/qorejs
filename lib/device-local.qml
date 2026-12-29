// `Remote` of the `State` module when the device document runs in the same engine
// (`qorejs --serve-web app.qml --device device.qml`): the same proxies as with
// lib/device-remote.qml, bound to the device itself. lib/device-proxy.js puts this file beside a
// copy of that document (DeviceRoot.qml) and the generated bridge.js.
//
// One device per engine, so with a Session per tab each tab has one of its own. That is wrong
// for hardware that only one can use; such a page runs with `--broadcast`.
pragma Singleton
import QtQml
import State
import "bridge.js" as Bridge

QtObject {
    id: root

    readonly property bool connected: true
    signal disconnected()
    signal interfaceChanged()
    // As in lib/device-remote.qml; there is no link.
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
    property int idleInterval: 10000
    property int answerTimeout: 5000
    function requestPhy(want) { return Promise.reject(new Error("not a BLE link")); }

    function reconnect() {}

    // A copy in the module's folder: it can only import modules, no files beside it.
    property DeviceRoot _dev: DeviceRoot { }

    function register(id, proxy) {
        // A binding for each property: no need to know its NOTIFY signal.
        Bridge.PROPS.forEach(function (p) {
            proxy[p] = Qt.binding(function () { return _dev[p]; });
        });
        _links.push({ proxy: proxy, cut: Bridge.connectSignals(_dev, proxy) });
    }

    // The bindings end with the proxy; the signal connections are the device's and have to
    // be cut.
    property var _links: []
    function unregister(id, proxy) {
        _links = _links.filter(function (l) {
            if (l.proxy !== proxy) return true;
            l.cut();
            return false;
        });
    }

    // A read-only property refuses the value by itself.
    function setProp(id, name, v) {
        try { _dev[name] = v; }
        catch (e) { console.warn("Device.setProp(" + name + "):", e.message); }
    }

    // A promise, as from a device that is far away.
    function call(id, name, args) {
        try { return Promise.resolve(_dev[name].apply(_dev, args)); }
        catch (e) { return Promise.reject(e); }
    }
}
