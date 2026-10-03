// CliView — the web projection of a CLI core (plans/cli-wui.md), the third
// front-end over lib/cli.js after the line host (cli-tui.qml) and the terminal
// view (cli-view.qml). Pure QML over `Wui` elements — zero C++, zero
// `require` of cli.js: it only talks to the core's public surface
// (root/node/exec/subscribe/help), the same contract cli-view.qml uses.
//
//   import Wui
//   import CliWeb
//   Page {
//       Router { id: router }
//       Component.onCompleted: page.core = ...   // the DOC builds the core
//       CliView { core: page.core; path: router.path }
//   }
//
// The cli path IS the URL: nav links are plain <a href="#/net/interface">, so
// hash or Path mode, back/forward and deep links all work with no navigation
// code here (`linkPrefix` picks "#" vs ""). The view is router-agnostic —
// it never navigates, it renders `path`.
//
// Read path only (slice 2): nav, table, singleton, container index, help
// pane, live refresh (subscribe push + opt-in poll). Writes (set/add/remove
// forms, verbs) are slice 3 — `readOnly` and `verbs` are declared now so the
// document API is stable: readOnly must mean the write controls are never
// CREATED, not hidden (the DOM is a server-side tree — a hidden control is
// clickable by a hostile client, an absent one is not).
//
// The view drives the MODEL only: core.exec(path, verb, opts), never the line
// grammar (dispatch). That keeps `js` (a grammar verb that evals arbitrary JS)
// unreachable from a browser by construction — a security boundary, not a
// style choice (plans/cli-wui.md §2.3).
import QtQml
import Wui

Div {
    id: root
    classes: ["cliweb"]

    // ---- API ---------------------------------------------------------------
    property var core: null
    property string path: "/"          // from the doc's Router; "" is the root
    property string linkPrefix: "#"    // "#" hash mode, "" for Router.Path
    property bool readOnly: false      // write controls never created (§2.4)
    property var verbs: "all"          // "all"|"none"|[names] — slice 3
    property int pollMs: 0             // pull-only backends (array/sql/live)

    // ---- state -------------------------------------------------------------
    property string normPath: path === "" ? "/" : path
    property var current: core ? core.node(normPath) : null
    property var items: []             // last exec('print').items
    property string errText: ""
    property var unsub: null

    onCoreChanged: buildNav()
    onCurrentChanged: reselect()

    function reselect() {
        if (unsub) { unsub(); unsub = null }
        items = []
        errText = ""
        if (!current) return
        refresh()
        if ((current.kind === 'resource' || current.kind === 'singleton') && core.subscribe)
            unsub = core.subscribe(normPath, refresh)
    }

    // Re-read the current node. A push (subscribe) or poll lands here; the
    // keyed Repeater + the sync core's value dedup keep an unchanged re-print
    // from costing any frame.
    function refresh() {
        if (!current || current.kind === 'container') { items = []; return }
        var env = core.exec(normPath, 'print', {})
        if (env && env.ok) {
            items = env.items
            errText = ""
        } else {
            items = []
            errText = env && env.errors && env.errors.length ? env.errors[0].msg : "(print failed)"
        }
    }

    // ---- nav model: DFS walk of core.root, done once ------------------------
    property var nav: []
    function buildNav() {
        var out = []
        function walk(node, accPath, depth) {
            if (!node.children) return
            var keys = Object.keys(node.children)
            for (var i = 0; i < keys.length; i++) {
                var ch = node.children[keys[i]]
                var p = accPath + "/" + keys[i]
                out.push({ name: keys[i], path: p, depth: depth })
                if (ch.children) walk(ch, p, depth + 1)
            }
        }
        if (core && core.root) walk(core.root, "", 0)
        nav = out
    }

    Component.onCompleted: buildNav()

    // ---- layout --------------------------------------------------------------
    Div {
        classes: ["cliweb-body"]

        // Left: the command tree as links. Plain <a>s — the browser navigates
        // natively, the doc's Router follows, `path` comes back around.
        Nav {
            classes: ["cliweb-nav"]
            Repeater {
                model: root.nav
                delegate: Div {
                    classes: ["cliweb-navitem", "d" + modelData.depth]
                             .concat(modelData.path === root.normPath ? ["selected"] : [])
                    A { href: root.linkPrefix + modelData.path; text: modelData.name }
                }
            }
        }

        // Right: the selected node.
        Main {
            classes: ["cliweb-main"]

            H2 { text: root.normPath }

            // No such node (a stale deep link): say so, don't render a table.
            P {
                classes: ["cliweb-error"]
                visible: !root.current
                text: "no such node: " + root.normPath
            }

            // resource + singleton: the table. Rows are exec('print').items
            // keyed by row id (plans/cli-wui.md §4.1) — an untouched row costs
            // nothing on a re-print, and a write names its row by id, never an
            // index into this table.
            Div {
                id: tablePane
                classes: ["cliweb-tablepane"]
                visible: root.current && (root.current.kind === 'resource' || root.current.kind === 'singleton')
                Table {
                    classes: ["cliweb-table"]
                    Thead {
                        Tr {
                            Repeater {
                                model: root.current && root.current.schema ? root.current.schema : []
                                delegate: Th { text: modelData.name }
                            }
                        }
                    }
                    Tbody {
                        Repeater {
                            keyField: "id"
                            model: root.items
                            delegate: Tr {
                                id: row
                                classes: ["cliweb-row"]
                                // Capture the row before the nested Repeater's
                                // modelData (a schema field) shadows it.
                                property var rowData: modelData
                                Repeater {
                                    model: root.current && root.current.schema ? root.current.schema : []
                                    delegate: Td {
                                        property var v: row.rowData[modelData.name]
                                        property bool isBool: modelData.type === 'bool'
                                        // Bool cells carry a class, not a colour:
                                        // the tint lives in the page's CSS (§3).
                                        text: isBool ? (v ? "true" : "false")
                                             : (v === undefined || v === null ? "" : String(v))
                                        classes: isBool ? (v ? ["on"] : ["off"]) : []
                                    }
                                }
                            }
                        }
                    }
                }
                P {
                    classes: ["cliweb-error"]
                    visible: root.errText !== ""
                    text: root.errText
                }
                P {
                    classes: ["cliweb-empty"]
                    visible: root.current && root.items.length === 0 && root.errText === ""
                    text: "(no rows)"
                }
            }

            // container: child index — links keep the URL the navigation model.
            Div {
                visible: root.current && root.current.kind === 'container'
                Ul {
                    classes: ["cliweb-children"]
                    Repeater {
                        model: root.current && root.current.children ? Object.keys(root.current.children) : []
                        delegate: Li {
                            A {
                                href: root.linkPrefix + (root.normPath === "/" ? "" : root.normPath) + "/" + modelData
                                text: modelData
                            }
                        }
                    }
                }
            }

            // help pane: the node's help text (field list + verbs), raw.
            Aside {
                classes: ["cliweb-help"]
                Pre { text: root.core && root.current ? root.core.help(root.normPath) : "" }
            }
        }
    }

    // Optional poll for pull-only backends (array/sql/live have no onChanged).
    Timer {
        interval: root.pollMs > 0 ? root.pollMs : 1000
        repeat: true
        running: root.pollMs > 0
        onTriggered: root.refresh()
    }
}
