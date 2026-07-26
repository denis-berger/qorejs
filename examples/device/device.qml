// The real device — runs headless under `qorejs --serve-state`.
// A plain QtObject whose Q_PROPERTYs/signal/function become a real QMetaObject
// (tui-remote §5.2). Nothing here knows about the wire; --serve-state
// introspects it via repl.interfaceOf and streams its state.
import QtQml

QtObject {
    id: root

    // The name clients see the proxy type under. A QML document's runtime
    // metaobject is called "QObject_QML_<n>", so the device names itself here
    // (--serve-state falls back to the file stem).
    objectName: "SystemInfo"

    // Streamed, read-only state.
    property string systemDescription: "qorejs device (synthetic)"
    property real cpuTemperature: 40.0

    // Immutable identity — a genuinely read-only property: a remote `set` on it
    // must be refused (the metaobject IS the ACL, §10.7).
    readonly property string model: "CM4"

    // Two-way state: the client may write this (see the `set` frame path).
    property bool ledOn: false

    // Fired past a threshold — proves SignalEmission -> client onXyz.
    signal temperatureAlarm(real temp)

    // Remotely callable — proves MethodCall -> MethodReturn (a Promise client-side).
    function toggleLed() { ledOn = !ledOn; return ledOn }
    function getLed() { return ledOn }
    function echo(a, b) { return a + ":" + b }        // arg round-trip
    function boom() { throw new Error("kaboom") }      // rejects the client Promise

    // Document-internal: the leading `_` keeps it OFF the wire. The convention
    // has to cover methods, not just properties — the published method list is
    // an ACL, and a device's private helpers (a file reader, a raw poke) are
    // exactly what must not become callable by a remote peer.
    function _secret() { return "never reachable from a client" }

    // Synthetic temperature ramp so the POC needs no real /sys hardware. Sawtooth
    // 40->85 stepping 5°C/500ms; crosses 80 once per cycle -> one alarm.
    // console.log here runs in the SERVE process, so it prints on the server's
    // console (quirk #8/#35: QML console.* -> stdout via the message handler).
    property var _tick: Timer {
        interval: 500; running: true; repeat: true
        onTriggered: {
            var t = root.cpuTemperature + 5
            if (t > 85) t = 40
            root.cpuTemperature = t
            if (t >= 80) { console.warn("device: temperatureAlarm", t); root.temperatureAlarm(t) }
        }
    }

    Component.onCompleted: console.log("device: loaded", systemDescription)
    onLedOnChanged: console.log("device: ledOn ->", ledOn)
}
