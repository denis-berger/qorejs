// CliView (import CliWeb) without a server: what it leaves behind, and paths that
// come from the address bar.
import QtQml
import Wui
import CliWeb

Page {
    id: page
    property var core: null
    property int failed: 0
    function is(got, want, what) { if (got !== want) { failed++; console.log("FAIL " + what + ": got " + got + ", want " + want); } }

    QtObject { id: device; property int a: 1 }
    Component { id: view; CliView {} }

    property var views: []
    Component.onCompleted: {
        var cli = require("../lib/cli.js");
        core = cli.tree({ sys: cli.singleton({ schema: { a: "int" }, backend: cli.qobject(device) }) });
        for (var i = 0; i < 3; i++) views.push(view.createObject(page, { core: core, path: "/sys" }));
        is(core.node("/sys")._subs.length, 3, "subscriptions of three views");
        views.forEach(v => v.destroy());
        ["/constructor", "/toString", "/__proto__", "/sys/hasOwnProperty"].forEach(p => {
            var v = view.createObject(page, { core: core, path: p });
            is(v.current, null, p);
            v.destroy();
        });
    }
    Timer {
        interval: 50; running: true
        onTriggered: {
            page.is(page.core.node("/sys")._subs.length, 0, "subscriptions of views that are gone");
            device.a = 2;                       // nobody left to throw at
            console.log(page.failed ? page.failed + " failed" : "cli web ok");
            Qt.exit(page.failed ? 1 : 0);
        }
    }
}
