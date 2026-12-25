// Client half of test-rung5-robust.sh: several proxies of one device, and a
// call made while the link is down.
//   qorejs --remote-state host:port fixtures/rung5-instances.qml
import QtQml
import Device

QtObject {
    id: t
    property int bad: 0
    property var heard: []
    property Robust a: Robust { onNote: w => t.heard.push("a:" + w) }
    property Robust b: Robust { onNote: w => t.heard.push("b:" + w) }
    property Component maker: Component { Robust { onNote: w => t.heard.push("c:" + w) } }

    function same(got, want, msg) {
        if (got === want) { console.log("PASS " + msg); return; }
        console.log("FAIL " + msg + ": got " + JSON.stringify(got) + ", want " + JSON.stringify(want));
        bad++;
    }

    property Timer s1: Timer {
        interval: 300; running: true
        onTriggered: {
            t.same(t.a.open > 0 && t.a.open === t.b.open, true, "both instances have the dump");
            t.a.setOpen(70);
            t.same(t.a.open + "," + t.b.open, "70,70", "a write shows in both");
            var c = t.maker.createObject(t);
            t.same(c.open, 70, "an instance created later starts with the current state");
            c.destroy();
            t.s2.start();
        }
    }
    property Timer s2: Timer {
        interval: 100
        onTriggered: { t.a.tie(); t.b.touch(); t.s3.start(); }
    }
    property Timer s3: Timer {
        interval: 300
        onTriggered: {
            t.same(t.a.open + "," + t.b.open, "71,71", "a device-side change reaches both");
            t.same(t.heard.join(), "a:fine,b:fine", "a signal reaches both, and not the destroyed one");
            console.log("READY");           // the runner kills the device now
        }
    }
    property Connections down: Connections {
        target: Remote
        function onDisconnected() {
            t.a.ping().then(function () { t.same("resolved", "rejected", "a call while down"); })
                .catch(function (e) { t.same(e.message, "not connected", "a call while the link is down is rejected"); })
                .then(function () {
                    console.log(t.bad ? "INSTANCES FAILED" : "INSTANCES ALL PASS");
                    Qt.exit(t.bad ? 1 : 0);
                });
        }
    }
    property Timer guard: Timer {
        interval: 6000; running: true
        onTriggered: { console.log("FAIL timeout"); Qt.exit(1); }
    }
}
