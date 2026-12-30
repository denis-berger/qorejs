// The CLI for a device elsewhere (cli-tree.js):
//
//   qorejs --serve-state examples/device/device.qml 127.0.0.1:4242
//   qorejs --remote-state 127.0.0.1:4242 examples/device/cli-app.qml
//
//   /system/device> print          # as it is now
//   /system/device> set ledOn=true
//   /system/device> toggle         # calls a method of the device
//   /system/device> ?
//   /system/device> .exit
//
// Uses require(), so it needs qorejs and not only qoreml.
import QtQml
import Device

QtObject {
    id: app

    property SystemInfo sys: SystemInfo {}

    property var core: null

    // In a document this is relative to the document, in a script to the current folder.
    function path(rel) { return String(Qt.resolvedUrl(rel)).replace("file://", ""); }

    Component.onCompleted: {
        var cli = require(app.path("../../lib/cli.js"));
        app.core = require(app.path("cli-tree.js")).build(cli, app.sys);
        cli.runTui(app.core);            // the Tui line front-end
    }
}
