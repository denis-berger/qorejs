// Rung-5 device-state seam — hand-written proxy (tui-remote.md §6.3, POC).
//
// Mirrors device.qml's QMetaObject surface by hand (Phase 2 codegens this from
// the introspected InterfaceDesc). Properties hold the last streamed value;
// methods/writes forward through Device.Remote. Fixed objectId 0 (single
// instance).
import QtQml
import Device

QtObject {
    id: root

    property string systemDescription: ""
    property real cpuTemperature: 0
    property bool ledOn: false
    // Mirrors the device's read-only `model`. Plain (writable) here — the proxy
    // just holds the streamed value; read-only-ness is enforced device-side.
    property string model: ""

    signal temperatureAlarm(real temp)

    // Method calls -> Promise (resolved by the device's MethodReturn).
    function toggleLed() { return Remote.call(0, "toggleLed", []); }
    function getLed() { return Remote.call(0, "getLed", []); }

    // Two-way write. Explicit setter (not a property binding) so the streamed
    // `ledOn` update doesn't loop back into a write.
    function setLed(v) { Remote.setProp(0, "ledOn", v); }

    Component.onCompleted: Remote.register(0, root)
}
