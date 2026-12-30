// What a device refuses, and how the app hears of it; rung5-check.qml has what works.
//
//   qorejs --remote-state host:port tests/tui/fixtures/rung5-negative.qml
//
//   reject    a method that throws: the promise fails with its message
//   readonly  has no setter here
//   filter    a Timer as a property is not sent
//   order     the values come after Component.onCompleted, which sees zeros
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

        // The values are still on their way: zeros are right here.
        if (t.sys.model !== "")
            return t.fail("expected the pre-dump zero value, got model=" + t.sys.model);
        console.log("PASS pre-dump read sees the zero value (bindings fill in later)");

        if (typeof t.sys._tick !== "undefined")
            return t.fail("_tick leaked into the proxy: " + t.sys._tick);
        console.log("PASS non-streamable property dropped from the proxy");

        if (typeof t.sys.systemDescription !== "string")
            return t.fail("scalar property missing beside the dropped one");
        console.log("PASS scalars beside it came through");

        // 2) a readonly property can be read. It never changes, so it comes only once, when the
        //    proxy asks for what it has missed.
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
