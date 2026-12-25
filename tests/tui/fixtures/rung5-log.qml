// Rung-5 log channel (plans/009-tui-remote.md §6.4) — the device's log records ride
// the state socket and are INJECTED into the client's own Log, so they appear in
// Log.history() beside the client's own, under a "dev." category prefix.
//
//   qorejs --remote-state host:port tests/tui/fixtures/rung5-log.qml
//
// Proven here: a device-side console.log (category inferred from device.qml →
// "device", quirk #35) reaches this process as "dev.device" with its level,
// message and device timestamp intact. The record is provoked, not waited for:
// toggleLed() makes the device log "device: ledOn -> …" on its own console.
import QtQml
import Log
import Device

QtObject {
    id: t

    property SystemInfo sys: SystemInfo {}
    property int ticks: 0

    function fail(msg) { console.log("FAIL " + msg); Qt.exit(1) }

    // A device record is one round-trip AND one deferred flush away, so poll
    // rather than assert once.
    property Timer poll: Timer {
        interval: 100; repeat: true; running: true
        onTriggered: t.check()
    }

    function check() {
        t.ticks++
        var h = Log.history()
        for (var i = 0; i < h.length; i++) {
            var r = h[i]
            if (String(r.category).indexOf("dev.") !== 0) continue
            // The device HOST's own narration (▲ connect / ▶ frame echoes) is
            // muted at its backend: shipping a frame echo would make every frame
            // log a frame. Anything of its shape here means that mute broke.
            if (String(r.msg).indexOf("▶") >= 0 || String(r.msg).indexOf("▲") >= 0)
                return t.fail("server narration leaked onto the wire: " + r.msg)
            if (r.category !== "dev.device") continue
            if (String(r.msg).indexOf("ledOn ->") < 0) continue
            if (r.level !== "dbg")
                return t.fail("device record arrived at level " + r.level + ", expected dbg")
            if (!r.time || r.time <= 0)
                return t.fail("injected record lost its timestamp")
            console.log("PASS device record injected:", r.category, r.level, r.msg)
            console.log("RUNG5 LOG OK")
            return Qt.exit(0)
        }
        if (t.ticks > 50)
            return t.fail("no dev.device record after 5s (log channel silent)")
    }

    Component.onCompleted: {
        // Make the device log: onLedOnChanged does a console.log on its side.
        t.sys.toggleLed()
    }
}
