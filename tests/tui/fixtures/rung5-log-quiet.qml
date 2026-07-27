// Rung-5 log channel, subscription half (§6.4) — the client narrows what the
// device ships via the `logfilter` control frame (QOREJS_REMOTE_LOG=wrn here).
//
//   QOREJS_REMOTE_LOG=wrn qorejs --remote-state host:port \
//       tests/tui/fixtures/rung5-log-quiet.qml
//
// Proven: the device's dbg records ("device: ledOn -> …", provoked below) are
// dropped at the DEVICE — filtered before the wire, not hidden here — while its
// warnings (the temperature alarm, ~4s into the sawtooth) still arrive. The
// negative half needs the positive one in the same run: "no dbg record" alone
// would also pass on a channel that is simply dead.
import QtQml
import Log
import Device

QtObject {
    id: t

    property SystemInfo sys: SystemInfo {}
    property int ticks: 0

    function fail(msg) { console.log("FAIL " + msg); Qt.exit(1) }

    property Timer poll: Timer {
        interval: 100; repeat: true; running: true
        onTriggered: t.check()
    }

    function check() {
        t.ticks++
        var h = Log.history()
        var warned = false
        for (var i = 0; i < h.length; i++) {
            var r = h[i]
            if (String(r.category).indexOf("dev.") !== 0) continue
            if (r.level === "dbg" || r.level === "inf")
                return t.fail("filtered-out record arrived: " + r.level + " " + r.msg)
            if (r.level === "wrn") warned = true
        }
        if (warned) {
            console.log("PASS wrn passed the filter, dbg did not")
            console.log("RUNG5 LOGFILTER OK")
            return Qt.exit(0)
        }
        if (t.ticks > 150)   // the device's alarm needs ~4s of its ramp
            return t.fail("no dev.* warning after 15s (channel dead, not filtered)")
    }

    Component.onCompleted: t.sys.toggleLed()   // provokes a dbg record device-side
}
