// Rung-5 seam — what the generated proxy must NOT have, and how failures reach
// the app document. The mirror of rung5-check.qml (which proves the four happy
// paths); everything here is a device affordance that exists precisely so the
// client can be shown refusing or reporting it.
//
//   qorejs --remote-state host:port tests/tui/fixtures/rung5-negative.qml
//
// Proven:
//   reject   — a device-side throw (boom()) REJECTS the call Promise, message
//              carried across the wire (not a silent resolve — quirk #17 makes
//              a swallowed rejection look like success)
//   readonly — no setter is generated for a device `readonly` property, so the
//              app can't even express the write the device would refuse
//   filter   — a non-streamable property (`_tick`, a Timer) is absent from the
//              proxy entirely, while the scalars around it came through
//   order    — the connect-time dump lands AFTER the app document's
//              Component.onCompleted, so an imperative read there sees the
//              proxy's zero value; bindings (and a later read) get the real one
import QtQml
import Device

QtObject {
    id: t

    property bool gotReject: false

    function fail(msg) { console.log("FAIL " + msg); Qt.exit(1); }

    property SystemInfo sys: SystemInfo {}

    Component.onCompleted: {
        // 1) shape checks — synchronous, on the generated type itself.
        if (typeof t.sys.setLedOn !== "function")
            return t.fail("setLedOn() missing: a writable device property must get a setter");
        console.log("PASS setter generated for the writable property");

        if (typeof t.sys.setModel !== "undefined")
            return t.fail("setModel() exists: a device `readonly` property must not get one");
        console.log("PASS no setter for the device-side readonly property");

        // The dump has NOT arrived yet — the proxy registers with the relay in
        // its own onCompleted, i.e. during this same load, while the frame is
        // still in flight. Zero values here are correct, not a bug; the value
        // checks below run off a Timer for that reason.
        if (t.sys.model !== "")
            return t.fail("expected the pre-dump zero value, got model=" + t.sys.model);
        console.log("PASS pre-dump read sees the zero value (bindings fill in later)");

        if (typeof t.sys._tick !== "undefined")
            return t.fail("_tick leaked into the proxy: " + t.sys._tick);
        console.log("PASS non-streamable property dropped from the proxy");

        if (typeof t.sys.systemDescription !== "string")
            return t.fail("scalar property missing beside the dropped one");
        console.log("PASS scalars beside it came through");

        // 2) the dump lands a beat later — a device `readonly` property is
        //    read-only for the CLIENT's writes, not invisible, and it is the
        //    one property that never streams again (no NOTIFY, so if the
        //    relay's replay-on-register were broken it would stay empty).
        t.dumpWait.start();
    }

    property Timer dumpWait: Timer {
        interval: 50; repeat: true; running: false
        property int tries: 0
        onTriggered: {
            if (t.sys.model === "" && ++tries < 40) return;
            stop();
            if (t.sys.model !== "CM4")
                return t.fail("readonly property never streamed: model=" + t.sys.model);
            console.log("PASS readonly property streams (replayed from the dump): model=" + t.sys.model);
            t.checkReject();
        }
    }

    function checkReject() {
        // 3) the failure path: a device throw must REJECT, not resolve.
        t.sys.boom().then(function (v) {
            t.fail("boom() resolved with " + v + " — a device throw must reject");
        }).catch(function (e) {
            if (!/kaboom/.test(e.message))
                return t.fail("boom() rejected with the wrong message: " + e.message);
            t.gotReject = true;
            console.log("PASS device throw -> rejected Promise: " + e.message);
            console.log("RUNG5 NEGATIVE ALL PASS");
            Qt.exit(0);
        });
    }

    property var _guard: Timer {
        interval: 6000; running: true
        onTriggered: t.fail("timeout reject=" + t.gotReject)
    }
}
