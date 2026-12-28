// A web admin page for a box, with no page-specific UI code: the command tree
// in admin-tree.js is declared once, and the `CliWeb` module projects it —
// nav, tables, schema-driven forms, inline remove confirm, custom verbs,
// export. The same tree runs as a line CLI and a terminal view from
// examples/cli-admin.js.
//
//   qorejs --serve-web examples/wui/cli-admin.qml --web-root examples/wui/web
//
// then open http://<device>:4242/#/config/user.
//
//  - The cli path IS the URL: #/net/interface is a deep link, back/forward
//    work, a bookmark lands on the node.
//  - Each tab builds its own core (a QJSValue never crosses session engines),
//    so the backends decide what is shared: /proc and the SQLite file are the
//    same truth in every tab; the AdminDevice object below is per tab.
//    --broadcast makes ONE shared document — and one shared navigation:
//    every viewer follows whoever clicks a link.
//  - Live: /config/device pushes (qobject NOTIFY — try two front-ends); the
//    /proc nodes and the SQL table are re-read every `pollMs`, and an
//    unchanged re-read costs no traffic (keyed Repeater + value dedup).
//  - Roles: with QOREJS_REMOTE_TOKENS="admin:<tok>,viewer:<tok2>" the login
//    page decides the principal, and a "viewer" gets readOnly — the write
//    controls are never created, so a hostile browser has nothing to click.
//  - Security boundary: the view calls core.exec only, never the line grammar,
//    so the CLI's `js` verb (evaluate JS) is unreachable from a browser.
//
// The SQLite file defaults to /tmp/qorejs-cli-admin.sqlite
// ($QORE_ADMIN_DB overrides); without the Sql plugin the users are in memory,
// for each tab its own. Linux only (/proc).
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
