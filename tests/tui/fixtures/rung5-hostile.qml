// Client half of the name-collision test — see fixtures/device-hostile.qml for
// what the device does to provoke it. Proves the generated module still WORKS
// after codegen resolved the collisions (it already proved it compiles by
// getting here: no module means no types means this document can't load).
//
//   qorejs --remote-state host:port fixtures/rung5-hostile.qml
import QtQml
import Device

QtObject {
    id: t

    property bool gotSignal: false
    property bool gotCall: false

    function fail(msg) { console.log("FAIL " + msg); Qt.exit(1); }

    property Hostile sys: Hostile {
        // Both parameters were renamed by codegen (`root` is reserved, `a0`
        // collided with the synthesized fallback); the handler must still
        // receive them positionally and in order.
        onFired: function (a, b) {
            if (t.gotSignal) return;
            if (a !== "tick" || b !== 1) return t.fail("signal args mangled: " + a + "," + b);
            t.gotSignal = true;
            console.log("PASS signal with rewritten params: fired(" + a + ", " + b + ")");
            t.done();
        }
    }

    function done() { if (gotSignal && gotCall) { console.log("RUNG5 HOSTILE ALL PASS"); Qt.exit(0); } }

    Component.onCompleted: {
        if (typeof t.sys._hidden !== "undefined") return t.fail("_hidden leaked to the client");
        if (typeof t.sys._tick !== "undefined") return t.fail("_tick leaked to the client");
        if (typeof t.sys.setLedOn !== "function") return t.fail("setLedOn missing");
        console.log("PASS underscore members dropped, setLedOn present");

        // setLedOn is the DEVICE's method (it claimed the name before the
        // setter could be generated), so it returns a Promise and the write
        // happens device-side — the app can't tell, which is the point.
        var r = t.sys.setLedOn(true);
        if (!r || typeof r.then !== "function")
            return t.fail("setLedOn did not return a Promise — the local setter won the name");
        r.then(function (v) {
            if (v !== true) return t.fail("setLedOn() -> " + v);
            console.log("PASS the device method won the setter's name: setLedOn(true) -> " + v);
            // Args survive the parameter rewrite in the same order.
            t.sys.join("x", "y").then(function (j) {
                if (j !== "x|y") return t.fail("join() -> " + j);
                console.log("PASS rewritten method params keep their order: join(x,y) -> " + j);
                t.gotCall = true;
                t.done();
            }).catch(function (e) { t.fail("join(): " + e.message); });
        }).catch(function (e) { t.fail("setLedOn(): " + e.message); });
    }

    property Timer guard: Timer {
        interval: 8000; running: true
        onTriggered: t.fail("timeout signal=" + t.gotSignal + " call=" + t.gotCall)
    }
}
