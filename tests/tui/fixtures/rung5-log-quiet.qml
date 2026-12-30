// What the log of the device sends can be limited, here to warnings (§6.4):
//
//   QOREJS_REMOTE_LOG=wrn qorejs --remote-state host:port tests/tui/fixtures/rung5-log-quiet.qml
//
// The dbg records do not arrive, the temperature alarm after 4 s does: without it, a log that is
// dead would pass, too.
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
