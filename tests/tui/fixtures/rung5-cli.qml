// The hierarchical CLI (lib/cli.js) driving a REMOTE device — the model half of
// examples/device/cli-app.qml, dispatched programmatically so no terminal is
// needed (the example's Tui front-end wants one; the core doesn't).
//
//   qorejs --remote-state host:port fixtures/rung5-cli.qml
//
// Proves the two features compose: cli.qobject REFLECTS the generated proxy's
// schema (repl.schemaOf over a codegen'd QML type), `print` reads streamed
// state, `set` reaches the DEVICE through the generated setter, a device-side
// readonly property is refused with a useful message, and a custom verb fires a
// remote method call.
import QtQml
import Device

QtObject {
    id: t

    property SystemInfo sys: SystemInfo {}
    property var cli: null
    property var core: null

    function path(rel) { return String(Qt.resolvedUrl(rel)).replace("file://", ""); }
    function fail(msg) { console.log("FAIL " + msg); Qt.exit(1); }

    Component.onCompleted: {
        t.cli = require(t.path("../../../lib/cli.js"));
        t.core = require(t.path("../../../examples/device/cli-tree.js")).build(t.cli, t.sys);
        t.settle.start();          // let the connect-time dump land first
    }

    // The dump arrives after this document loads, so wait for real state before
    // asserting on `print` output (fixtures/rung5-negative.qml covers that
    // ordering explicitly).
    property Timer settle: Timer {
        interval: 50; repeat: true; running: false
        property int tries: 0
        onTriggered: {
            if (t.sys.model === "" && ++tries < 40) return;
            stop();
            t.check();
        }
    }

    function check() {
        // 1) the prompt follows the tree, and the schema was REFLECTED off the
        //    generated proxy — nothing here declared a field list.
        if (t.core.prompt().indexOf("/system/device") < 0)
            return t.fail("prompt: " + t.core.prompt());

        var out = String(t.core.dispatch("print"));
        if (out.indexOf("model") < 0 || out.indexOf("CM4") < 0)
            return t.fail("print did not show streamed remote state:\n" + out);
        if (out.indexOf("cpuTemperature") < 0)
            return t.fail("print missed a streamed property:\n" + out);
        console.log("PASS print reflects remote state");

        // 2) a `set` must reach the DEVICE, not just the client's copy. The
        //    device echo-suppresses the write, so read it back with a call.
        t.core.dispatch("set ledOn=true");
        t.sys.getLed().then(function (v) {
            if (v !== true) return t.fail("set ledOn=true did not reach the device (getLed -> " + v + ")");
            console.log("PASS set wrote through to the device");

            // 3) a device-side readonly property has no setter, so the model
            //    write fails with a useful message instead of silently
            //    mutating the client's copy.
            var err = String(t.core.dispatch("set model=PWNED"));
            if (!/read-only/.test(err))
                return t.fail("set model was not refused: " + err);
            if (t.sys.model !== "CM4")
                return t.fail("refused set still changed the client copy: " + t.sys.model);
            console.log("PASS readonly property refused client-side: " + err.trim());

            // 4) a custom verb on a singleton node -> a remote method call.
            var v = String(t.core.dispatch("toggle"));
            if (!/sent/.test(v)) return t.fail("toggle verb: " + v);
            t.sys.getLed().then(function (led) {
                if (led !== false)
                    return t.fail("toggle did not reach the device (led=" + led + ")");
                console.log("PASS custom verb -> remote method call");
                console.log("RUNG5 CLI ALL PASS");
                Qt.exit(0);
            });
        }).catch(function (e) { t.fail("call: " + e.message); });
    }

    property Timer guard: Timer {
        interval: 10000; running: true
        onTriggered: t.fail("timeout")
    }
}
