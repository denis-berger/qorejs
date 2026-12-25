// Proxy half of test-rung5-write.sh: a client's own writes show in its proxies.
//   qorejs --remote-state host:port fixtures/rung5-write.qml
import QtQml
import Device

QtObject {
    id: t
    property Writable dev: Writable {}
    property int bad: 0

    function same(got, want, msg) {
        if (got === want) { console.log("PASS " + msg); return; }
        console.log("FAIL " + msg + ": got " + JSON.stringify(got) + ", want " + JSON.stringify(want));
        bad++;
    }

    Component.onCompleted: {
        // The raw half ran first and left its values; the dump replays them
        // after this handler, so start once the link has settled.
        start.start();
    }
    property Timer start: Timer {
        interval: 300
        onTriggered: {
            t.dev.setTemp(10);
            t.same(t.dev.temp, 10, "the writer's proxy takes its own write at once");
            t.dev.setLevel(500);
            t.dev.setWhole(3);
            settle.start();
        }
    }
    property Timer settle: Timer {
        interval: 400
        onTriggered: {
            t.same(t.dev.temp, 10, "the written value stays");
            t.same(t.dev.hot, false, "a derived property follows the write");
            t.same(t.dev.level, 100, "a clamped value replaces the one written");
            t.same(t.dev.whole, 3, "an accepted value is unchanged");
            console.log(t.bad ? "RUNG5 WRITE QML FAILED" : "RUNG5 WRITE QML ALL PASS");
            Qt.exit(t.bad ? 1 : 0);
        }
    }
    property Timer guard: Timer {
        interval: 6000; running: true
        onTriggered: { console.log("FAIL timeout"); Qt.exit(1); }
    }
}
