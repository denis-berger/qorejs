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
    property var lateViews: []
    Component.onCompleted: {
        var cli = require("../lib/cli.js");
        // A verb that is done later (plans/030-global-review.md, R15-4).
        var ends = [], late = cli.tree(cli.container({ children: { a: { b: {} } }, verbs: [
            cli.verb("scan", function () { return new Promise(function (ok, no) { ends.push([ok, no]); }); })] }));
        ["stays", "moves", "fails"].forEach(function (what) {
            var v = view.createObject(page, { core: late, path: "/" });
            v.report(late.exec("/", "scan", {}));
            is(v.outText, "…", what);
            if (what === "moves") v.path = "/a";
            lateViews.push(v);
        });
        ends[0][0]("found 3"); ends[1][0]("too late"); ends[2][1](new Error("no radio"));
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
            page.is(JSON.stringify(page.lateViews.map(v => [v.outOk, v.outText])),
                    '[[true,"found 3"],[true,""],[false,"no radio"]]', "verbs that are done later");
            page.is(page.core.node("/sys")._subs.length, 0, "subscriptions of views that are gone");
            device.a = 2;                       // nobody left to throw at
            console.log(page.failed ? page.failed + " failed" : "cli web ok");
            Qt.exit(page.failed ? 1 : 0);
        }
    }
}
