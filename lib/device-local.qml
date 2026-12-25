// The LOCAL back of the `Device` module ("one face, two backs",
// plans/027-wui-local-home.md §2/§4). Where device-remote.qml owns a WebSocket,
// this relay bridges the SAME generated proxies directly to a `device.qml`
// instance in the same engine — the device-hosted web home
// (`qorejs --serve-web app.qml --device device.qml`). The generator
// (lib/device-proxy.js writeLocalModule) copies this file verbatim into the
// module it builds, beside a copy of the device document (DeviceRoot.qml) and
// the generated bridge table (bridge.js).
//
// Hand-written on purpose: this is wiring, not interface. The app document
// cannot tell the two relays apart — same `Remote.connected`, same Promise
// shape from methods, same set<Name>() writes. "The import is the seam."
//
// One device per ENGINE: the singleton instantiates DeviceRoot once, and every
// proxy of the document bridges to it. Under `--serve-web` that means one
// device instance per tab in the default one-Session-per-tab mode — right for
// pure-state devices, wrong for exclusive hardware (a serial port, a J-Link).
// A real device's UI runs `--broadcast`: one document, one device, many
// viewers.
pragma Singleton
import QtQml
import Device
import "bridge.js" as Bridge

QtObject {
    id: root

    readonly property bool connected: true
    signal disconnected()
    signal interfaceChanged()
    // The relay's link status, fixed: there is no link (lib/device-remote.qml).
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

    // The remote relay dials its endpoint again; locally the device is right
    // here — a no-op that keeps the API identical.
    function reconnect() {}

    // The device, instantiated once per engine. Its imports must be module
    // imports (`import Qore`, …): the generator copies the document into the
    // module directory, so file-relative imports would not survive the copy.
    property DeviceRoot _dev: DeviceRoot { }

    function register(id, proxy) {
        // Continuous state mirroring: a binding per property, so a device
        // write lands in every proxy without the relay polling or needing
        // NOTIFY names. Proxy properties stay plain declarations — the same
        // shape the remote relay assigns externally.
        Bridge.PROPS.forEach(function (p) {
            proxy[p] = Qt.binding(function () { return _dev[p]; });
        });
        _links.push({ proxy: proxy, cut: Bridge.connectSignals(_dev, proxy) });
    }

    // The bindings above die with the proxy; the signal connections are the
    // device's and have to be cut.
    property var _links: []
    function unregister(id, proxy) {
        _links = _links.filter(function (l) {
            if (l.proxy !== proxy) return true;
            l.cut();
            return false;
        });
    }

    // Writes go straight to the device — the metaobject IS the ACL: a
    // read-only property rejects the assignment on its own.
    function setProp(id, name, v) {
        try { _dev[name] = v; }
        catch (e) { console.warn("Device.setProp(" + name + "):", e.message); }
    }

    // Same call shape as the remote relay: always a Promise (resolved inside
    // a script-invoked function — quirk #33 makes this the reliable spot).
    function call(id, name, args) {
        try { return Promise.resolve(_dev[name].apply(_dev, args)); }
        catch (e) { return Promise.reject(e); }
    }
}
