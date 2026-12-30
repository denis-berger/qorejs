// CliWeb with each kind of node (wui-dom-check.js `cli`, `cli-write`, `cli-hostile`). The document
// makes its own tree, since nothing of another engine gets here (plans/done/024-cli-wui.md §2.1).
//   /net/interface   an Array, read again every pollMs; a verb with a form
//   /net/link        cli.live, only to read
//   /device/system   an object that says when it changes, as the Timer below does; a verb with a
//                    line for its arguments
// For "viewer" nothing to write with is made (§2.4).
import QtQml
import Wui
import CliWeb

Page {
    id: page
    title: "cli-web fixture"
    Router { id: router }

    property var core: null
    Component.onCompleted: {
        var cli = require(String(Qt.resolvedUrl("../../../lib/cli.js")).replace("file://", ""));
        page.core = cli.tree({
            net: {
                interface: cli.resource({
                    schema: {
                        name:    { type: "string", required: true },
                        kind:    { type: "enum", values: ["ether", "loopback"] },
                        up:      "bool",
                        mtu:     { type: "int", min: 576, max: 9216, default: 1500 },
                        address: { type: "string", readOnly: true }
                    },
                    backend: cli.array([
                        { name: "eth0", kind: "ether",    up: true,  mtu: 1500,  address: "10.0.0.4" },
                        { name: "usb0", kind: "ether",    up: false, mtu: 1500,  address: "" },
                        { name: "lo",   kind: "loopback", up: true,  mtu: 65536, address: "127.0.0.1" }
                    ]),
                    // A TYPED verb (schema-shaped params, §4.2): the view
                    // renders a form, the core validates before run().
                    verbs: [ cli.verb("ping", function (n, o) {
                        return "ping " + o.params.host + " x" + o.params.count;
                    }, { host: { type: "string", required: true },
                         count: { type: "int", min: 1, max: 10, default: 3 } }, "ping a host"),
                    // Free-form: move the first row to the end (re-added, so
                    // it gets a new id) — reorders the list UNDER a pending
                    // remove confirm, the §4.1 regression.
                    cli.verb("rotate", function (n) {
                        var rows = n.backend.list();
                        if (!rows.length) return "empty";
                        var first = rows[0];
                        n.backend.remove(first.id);
                        var copy = Object.assign({}, first);
                        delete copy.id;
                        n.backend.add(copy);
                        return "rotated " + first.name;
                    }, [], "move the first row to the end") ]
                }),
                link: cli.resource({
                    schema: { label: "string", speed: "int" },
                    backend: cli.live(function () {
                        return [ { label: "enp0", speed: 1000 }, { label: "enp1", speed: 100 } ];
                    })
                })
            },
            device: {
                system: cli.singleton({
                    schema: { hostname: "string", load: "int" },
                    backend: cli.qobject(sysobj),
                    verbs: [ cli.verb("reboot", function (n, o) {
                        return ("rebooting " + (o.args || []).join(" ")).trim();
                    }, [], "restart the box") ]
                })
            }
        });
    }

    // The qobject behind /device/system: auto-generated property NOTIFYs are
    // what the push path rides (a direct JS write fires NOTIFY, subscribe
    // fans out, the cell updates with no user action).
    QtObject {
        id: sysobj
        property string hostname: "box-7"
        property int load: 3
    }
    // Late enough for `cli` to see that nothing is sent before. Out here, as a QtObject takes no
    // children.
    Timer {
        interval: 1600
        running: true
        repeat: false
        onTriggered: sysobj.load = 9
    }

    CliView {
        core: page.core
        path: router.path
        readOnly: page.principal === "viewer"
        pollMs: 200
    }
}
