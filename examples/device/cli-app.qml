// A hierarchical CLI over a REMOTE device — `lib/cli.js` meets the rung-5 state
// seam. Two features built for unrelated reasons meet at the type system:
// `cli.qobject(obj)` is a live view of anything carrying Q_PROPERTYs + NOTIFY
// signals, and a codegen'd `Device` proxy is exactly that. So the same
// RouterOS-style shell that drives a local QTimer (examples/cli-qobject.js)
// drives a device across the network — see cli-tree.js for the model.
//
//   qorejs --serve-state examples/device/device.qml 127.0.0.1:4242
//   qorejs --remote-state 127.0.0.1:4242 examples/device/cli-app.qml
//
//   /system/device> print          # live remote state (schema REFLECTED)
//   /system/device> set ledOn=true # write -> `set` frame -> device
//   /system/device> toggle         # custom verb -> remote method call
//   /system/device> ?              # context help
//   /system/device> .exit
//
// An app document like any other (`import Device`, no transport in sight). The
// one unusual thing: it uses `require`, so it runs under qorejs but not under
// bare qoreml, which defines no JS globals.
import QtQml
import Device

QtObject {
    id: app

    // The remote device, as an ordinary QML type.
    property SystemInfo sys: SystemInfo {}

    property var core: null

    // `Qt.resolvedUrl` in a QML DOCUMENT resolves against that document (unlike
    // in a plain JS script, where it anchors on the CWD), so this finds the
    // model and lib/ from wherever the example was launched.
    function path(rel) { return String(Qt.resolvedUrl(rel)).replace("file://", ""); }

    Component.onCompleted: {
        var cli = require(app.path("../../lib/cli.js"));
        app.core = require(app.path("cli-tree.js")).build(cli, app.sys);
        cli.runTui(app.core);            // the Tui line front-end
    }
}
