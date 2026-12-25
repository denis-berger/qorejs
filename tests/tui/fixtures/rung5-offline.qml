// Offline start from a cached interface (plans/027-wui-local-home.md §4).
// QOREJS_OFFLINE_MODE picks the phase; test-rung5-offline.sh drives them:
//   prime   — normal connect; exits once the bridged state arrived (the host
//             wrote the interface cache on the way)
//   offline — started with the device DOWN: the app must be up with
//             Remote.connected === false and zero values, then go live once
//             the device appears (the fixture retries Remote.reconnect())
//   stale   — offline start, but the device that appears has a different
//             interface: the §10.14 guard must trip
//
//   QOREJS_DEVICE_CACHE=<dir> qorejs --remote-state host:port rung5-offline.qml
import QtQml
import Qore
import Device

QtObject {
    id: t
    readonly property string mode: Sys.getenv("QOREJS_OFFLINE_MODE")
    property bool done: false

    property SystemInfo sys: SystemInfo {}

    function finish(ok, msg) {
        if (t.done) return;
        t.done = true;
        console.error(msg);
        Qt.exit(ok ? 0 : 1);
    }
    function check() {
        if (t.done || !Remote.connected || t.sys.model !== "CM4" || !(t.sys.cpuTemperature > 0))
            return;
        if (t.mode === "prime")
            return t.finish(true, "OFFLINE_PRIME_OK");
        if (t.mode === "offline")
            t.sys.getLed().then(function (v) {
                t.finish(v === false || v === true, "OFFLINE_LIVE_OK led=" + v);
            }, function (e) { t.finish(false, "OFFLINE_FAIL call rejected: " + e); });
    }

    Component.onCompleted: {
        if (t.mode === "prime") return;
        // The whole point: the document is up before any device answered.
        if (Remote.connected || t.sys.model !== "")
            return t.finish(false, "OFFLINE_FAIL at start: connected=" + Remote.connected +
                                   " model=" + JSON.stringify(t.sys.model));
        console.error("OFFLINE_START_OK");
        retry.start();
    }

    property var _c: Connections {
        target: Remote
        function onConnectedChanged() { if (!Remote.connected) t.retry.start(); t.check() }
        function onDisconnected() { t.retry.start() }
        function onInterfaceChanged() {
            t.finish(t.mode === "stale", t.mode === "stale" ? "OFFLINE_STALE_OK"
                                                            : "OFFLINE_FAIL interface changed");
        }
    }
    property var _s: Connections {
        target: t.sys
        function onModelChanged() { t.check() }
        function onCpuTemperatureChanged() { t.check() }
    }

    property Timer retry: Timer {
        interval: 300; repeat: true
        onTriggered: { if (Remote.connected) stop(); else Remote.reconnect() }
    }
    property Timer guard: Timer {
        interval: 15000; running: true
        onTriggered: t.finish(false, "OFFLINE_FAIL timeout (" + t.mode + ")")
    }
}
