// A web page for the command tree in admin-tree.js, all made by the module CliWeb: navigation,
// tables, forms, verbs, export. examples/cli-admin.js has the same tree in a terminal.
//
//   qorejs --serve-web examples/wui/cli-admin.qml --web-root examples/wui/web
//
// then http://<device>:4242/#/config/user: the path in the CLI is the address.
//
//  - Each tab has a tree of its own. /proc and the SQLite file are the same for all; AdminDevice
//    is not. With --broadcast there is one page, and everybody goes where one clicks.
//  - /config/device shows a change at once, the others are read again every `pollMs`.
//  - QOREJS_REMOTE_TOKENS="admin:<tok>,viewer:<tok2>": "viewer" gets readOnly, and no controls
//    that write are ever made.
//  - No text from the browser gets to the parser of the CLI, so not to its `js` either.
//
// The file is /tmp/qorejs-cli-admin.sqlite or $QORE_ADMIN_DB. Linux only.
import QtQml
import Wui
import CliWeb

Page {
    id: page
    title: device.hostname + " — admin"
    stylesheets: ["cli-admin.css"]   // the page chrome; CliView brings its own CSS

    Router { id: router }
    AdminDevice { id: device }

    property var core: null
    Component.onCompleted: {
        var dir = String(Qt.resolvedUrl(".")).replace("file://", "");
        var cli = require(dir + "../../lib/cli.js");
        var admin = require(dir + "admin-tree.js");
        var dbPath = Sys.getenv("QORE_ADMIN_DB", "/tmp/qorejs-cli-admin.sqlite");
        page.core = admin.build(cli, { db: admin.openDb(dbPath), device: device });
    }

    Header {
        classes: ["admin-head"]
        H1 { text: device.hostname }
        Small { text: page.principal ? "signed in as " + page.principal : "" }
    }

    CliView {
        core: page.core
        path: router.path
        readOnly: page.principal === "viewer"
        pollMs: 2000
    }
}
