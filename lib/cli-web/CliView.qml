// CliView — the web projection of a CLI core (plans/done/024-cli-wui.md), the third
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
// Read: nav, table, singleton, container index, help pane, live refresh
// (subscribe push + opt-in poll). Write: a schema-driven form for add/set and
// typed verbs (one widget per field type, readOnly fields shown disabled and
// never submitted, only DIRTY fields submitted on set — echoing the whole row
// would re-fire every NOTIFY and overwrite a concurrent edit), field errors
// under their field, per-row remove behind an inline confirm, a button per
// custom verb (a free-form verb takes one args line), export into the output
// pane. A write names its row by id (core `ids`, §4.1), never by index.
//
// `readOnly` means the write controls are never CREATED, not hidden: every
// write subtree sits behind a count-model Repeater (0 when readOnly). The DOM
// is a server-side tree — a hidden control is clickable by a hostile client,
// an absent one is not (§2.4).
//
// The view drives the MODEL only: core.exec(path, verb, opts), never the line
// grammar (dispatch). That keeps `js` (a grammar verb that evals arbitrary JS)
// unreachable from a browser by construction — a security boundary, not a
// style choice (plans/done/024-cli-wui.md §2.3).
import QtQml
import Wui

Div {
    id: root
    classes: ["cliweb"]
    // The module's own stylesheet, embedded in the plugin and served by the
    // --serve-web host (plans/020-wui.md §9.14). Retune via --cliweb-* custom
    // properties in the app's stylesheet; `styles: []` drops it entirely.
    styles: ["_qore/mod/CliWeb/cli.css"]

    // ---- API ---------------------------------------------------------------
    property var core: null
    property string path: "/"          // from the doc's Router; "" is the root
    property string linkPrefix: "#"    // "#" hash mode, "" for Router.Path
    property bool readOnly: false      // write controls never created (§2.4)
    property var verbs: "all"          // custom verbs offered: "all"|"none"|[names]
    property int pollMs: 0             // pull-only backends (array/sql/live)

    // ---- state -------------------------------------------------------------
    property string normPath: path === "" ? "/" : path
    property var current: core ? core.node(normPath) : null
    property var items: []             // last exec('print').items
    property string errText: ""
    property var unsub: null
    property bool writable: !readOnly
    property bool isTable: !!current && (current.kind === 'resource' || current.kind === 'singleton')

    // ---- write state ---------------------------------------------------------
    property string formMode: ""       // "" closed | "add" | "set" | "verb"
    property string formVerb: ""       // formMode "verb": its name
    property var formIds: null         // formMode "set" on a resource: [row id]
    property var formSchema: []        // the fields the open form renders
    property var formOrig: ({})        // name -> pre-fill (string, or bool)
    property var formVals: ({})        // name -> what the widget holds now
    property var formErrs: ({})        // name -> message (field errors)
    property string formErr: ""        // an error naming no field
    property string verbArgs: ""       // the free-form verbs' args line
    property string outText: ""        // verb/export output
    property bool outOk: true

    // Custom verbs on the current node, filtered by `verbs`.
    property var verbList: {
        var cvs = current && current.customVerbs ? current.customVerbs : []
        if (verbs === "none") return []
        if (verbs === "all" || !verbs) return cvs
        return cvs.filter(function (cv) { return verbs.indexOf(cv.name) >= 0 })
    }
    property bool hasFreeVerb: verbList.some(function (cv) { return !cv.schema })

    // The backend's optional `caps` hint ({add, update, remove}; absent =
    // supported): a read-only live node gets no add/edit/remove controls at
    // all, instead of controls whose every use fails.
    function can(verb) {
        var c = current && current.backend ? current.backend.caps : null
        return !c || c[verb] !== false
    }
    property bool canAdd: !!current && current.kind === 'resource' && can("add")
    property bool canEdit: !!current && current.kind !== 'container' && can("update")
    property bool canRemove: !!current && current.kind === 'resource' && can("remove")
    property bool rowActions: writable && (canEdit || canRemove) && !!current && current.kind === 'resource'

    onCoreChanged: buildNav()
    onCurrentChanged: reselect()

    function reselect() {
        if (unsub) { unsub(); unsub = null }
        items = []
        errText = ""
        closeForm()
        outText = ""
        ++reports
        verbArgs = ""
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

    // ---- writes ------------------------------------------------------------
    // Every write goes through core.exec — the model layer, never dispatch.

    function prefill(field, v) {
        if (field.type === 'bool') return v === true
        return v === undefined || v === null ? "" : String(v)
    }
    function openForm(mode, schema, orig) {
        var vals = {}
        for (var k in orig) vals[k] = orig[k]
        formErrs = ({})
        formErr = ""
        formOrig = orig
        formVals = vals
        formSchema = schema
        formMode = mode
    }
    function closeForm() {
        formMode = ""
        formVerb = ""
        formIds = null
        formSchema = []
        formErrs = ({})
        formErr = ""
    }
    function openAdd() {
        var orig = {}
        current.schema.forEach(function (f) { orig[f.name] = prefill(f, f["default"]) })
        formIds = null
        openForm("add", current.schema, orig)
    }
    // Pre-fill from the row the user SAW (rowData), and target it by its id.
    function openSet(row) {
        if (current.kind === 'resource' && (!row || row.id === undefined)) {
            formErr = ""
            showOut(false, "set unavailable: row has no id (backend rows missing the key field?)")
            return
        }
        var orig = {}
        current.schema.forEach(function (f) { orig[f.name] = prefill(f, row ? row[f.name] : undefined) })
        formIds = current.kind === 'resource' ? [row.id] : null
        openForm("set", current.schema, orig)
    }
    function startVerb(cv) {
        if (cv.schema) {
            var orig = {}
            cv.schema.forEach(function (f) { orig[f.name] = prefill(f, f["default"]) })
            formVerb = cv.name
            openForm("verb", cv.schema, orig)
            return
        }
        // Free-form: the args line, split like the line grammar.
        var opts = core.args(verbArgs)
        report(opts.errors ? { ok: false, errors: opts.errors } : core.exec(normPath, cv.name, opts))
    }
    // How often something was reported: what a verb says later is of no interest any more
    // when there was something else since, or another page.
    property int reports: 0
    function exportNode() {
        var env = core.exec(normPath, 'export', {})
        if (env && env.ok) showOut(true, env.text === "" ? "(nothing to export)" : env.text)
        else report(env)
    }

    function submitForm() {
        if (formMode === "") return
        var params = {}
        for (var i = 0; i < formSchema.length; i++) {
            var f = formSchema[i]
            if (f.readOnly) continue
            var v = formVals[f.name]
            if (v === undefined) continue
            if (formMode === "verb") {
                if (v !== "") params[f.name] = v
            } else if (v !== formOrig[f.name]) {
                // add: an empty field is "not given" (defaults/required apply);
                // set: a cleared field is a real edit.
                if (formMode === "add" && v === "") continue
                params[f.name] = v
            }
        }
        var env
        if (formMode === "add") {
            env = core.exec(normPath, 'add', { params: params })
        } else if (formMode === "set") {
            if (!Object.keys(params).length) { closeForm(); return }   // nothing changed
            env = core.exec(normPath, 'set', formIds ? { ids: formIds, params: params } : { params: params })
        } else {
            env = core.exec(normPath, formVerb, { params: params })
        }
        if (!env || !env.ok) {
            var errs = {}, loose = []
            var list = env && env.errors ? env.errors : [{ msg: "(failed)" }]
            list.forEach(function (e) {
                if (e.field && formVals[e.field] !== undefined) errs[e.field] = e.msg
                else loose.push(e.msg)
            })
            formErrs = errs
            formErr = loose.join("; ")
            return
        }
        var verbForm = formMode === "verb"
        closeForm()
        if (verbForm) report(env)
        else refresh()
    }

    function removeRow(row) {
        report(core.exec(normPath, 'remove', { ids: [row.id] }), true)
    }

    // A verb/remove result: text (or the first error) into the output pane,
    // then re-read — the write may have changed the rows.
    function report(env, quietOk) {
        var mine = ++reports
        if (env && env.pending) {
            showOut(true, "…")
            env.pending.then(function (end) { if (mine === reports) report(end) })
        } else if (env && env.ok) {
            if (!quietOk) showOut(true, env.text !== undefined && env.text !== "" ? env.text : "ok")
        } else {
            showOut(false, env && env.errors && env.errors.length
                    ? env.errors.map(function (e) { return e.msg }).join("; ") : "(failed)")
        }
        refresh()
    }
    function showOut(ok, text) { outOk = ok; outText = text }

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
    // The core outlives the view (a page left, a viewer gone).
    Component.onDestruction: if (unsub) unsub()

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

            // Write toolbar: add (resource) / edit (singleton), one button per
            // custom verb (+ the args line for free-form ones), export.
            // Count-model Repeater: readOnly => never created (§2.4).
            Repeater {
                model: root.writable && root.current ? 1 : 0
                delegate: Div {
                    classes: ["cliweb-toolbar"]
                    Repeater {
                        model: root.canAdd ? 1 : 0
                        delegate: Button {
                            classes: ["cliweb-add"]
                            text: "add"
                            onClicked: root.openAdd()
                        }
                    }
                    Repeater {
                        model: root.canEdit && root.current.kind === 'singleton' ? 1 : 0
                        delegate: Button {
                            classes: ["cliweb-edit"]
                            text: "edit"
                            onClicked: root.openSet(root.items.length ? root.items[0] : null)
                        }
                    }
                    Repeater {
                        model: root.verbList
                        delegate: Button {
                            classes: ["cliweb-verb"]
                            attrs: ({ "data-verb": modelData.name })
                            text: modelData.name
                            onClicked: root.startVerb(modelData)
                        }
                    }
                    Input {
                        classes: ["cliweb-args"]
                        visible: root.hasFreeVerb
                        placeholder: "args"
                        value: root.verbArgs
                        onValueChanged: root.verbArgs = value
                    }
                    Button {
                        classes: ["cliweb-export"]
                        text: "export"
                        onClicked: root.exportNode()
                    }
                }
            }

            // resource + singleton: the table. Rows are exec('print').items
            // keyed by row id (plans/done/024-cli-wui.md §4.1) — an untouched row costs
            // nothing on a re-print, and a write names its row by id, never an
            // index into this table.
            Div {
                id: tablePane
                classes: ["cliweb-tablepane"]
                visible: root.isTable
                Table {
                    classes: ["cliweb-table"]
                    Thead {
                        Tr {
                            Repeater {
                                model: root.current && root.current.schema ? root.current.schema : []
                                delegate: Th { text: modelData.name }
                            }
                            Repeater {
                                model: root.rowActions ? 1 : 0
                                delegate: Th { text: "" }
                            }
                        }
                    }
                    Tbody {
                        Repeater {
                            keyField: "id"
                            model: root.items
                            delegate: Tr {
                                id: row
                                classes: ["cliweb-row"].concat(confirming ? ["confirming"] : [])
                                // Capture the row before the nested Repeater's
                                // modelData (a schema field) shadows it.
                                property var rowData: modelData
                                // Inline remove confirm (no dialog element):
                                // per-delegate state, which the keyed Repeater
                                // keeps across re-prints.
                                property bool confirming: false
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
                                Repeater {
                                    model: root.rowActions ? 1 : 0
                                    delegate: Td {
                                        classes: ["cliweb-actions"]
                                        Repeater {
                                            model: root.canEdit ? 1 : 0
                                            delegate: Button {
                                                classes: ["cliweb-rowedit"]
                                                visible: !row.confirming
                                                text: "edit"
                                                onClicked: root.openSet(row.rowData)
                                            }
                                        }
                                        Repeater {
                                            model: root.canRemove ? 1 : 0
                                            delegate: Span {
                                                Button {
                                                    classes: ["cliweb-remove"]
                                                    visible: !row.confirming
                                                    text: "remove"
                                                    onClicked: row.confirming = true
                                                }
                                                Span { visible: row.confirming; text: "remove?" }
                                                Button {
                                                    classes: ["cliweb-yes"]
                                                    visible: row.confirming
                                                    text: "yes"
                                                    // A forged click without the confirm
                                                    // step does nothing.
                                                    onClicked: if (row.confirming) { row.confirming = false; root.removeRow(row.rowData) }
                                                }
                                                Button {
                                                    classes: ["cliweb-no"]
                                                    visible: row.confirming
                                                    text: "no"
                                                    onClicked: row.confirming = false
                                                }
                                            }
                                        }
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

            // The form: add / set / a typed verb, one widget per field type.
            // Created only while open (and never when readOnly).
            Repeater {
                model: root.writable && root.formMode !== "" ? 1 : 0
                delegate: Form {
                    classes: ["cliweb-form", "mode-" + root.formMode]
                    // Enter in a field: the browser's implicit submission
                    // clicks the submit button (handled => preventDefault, no
                    // native submit); a bare submit event funnels here too.
                    onSubmitted: root.submitForm()
                    H3 {
                        text: root.formMode === "add" ? "add"
                            : root.formMode === "set" ? "set" + (root.formIds ? " " + root.formIds[0] : "")
                            : root.formVerb
                    }
                    Repeater {
                        model: root.formSchema
                        delegate: Div {
                            id: fieldBox
                            property var field: modelData
                            property string fname: modelData.name
                            property string err: root.formErrs[fname] || ""
                            classes: ["cliweb-field"].concat(err !== "" ? ["invalid"] : [])
                            Label { text: fieldBox.fname + (fieldBox.field.required ? " *" : "") }
                            // string / int / float
                            Repeater {
                                model: fieldBox.field.type !== 'bool' && fieldBox.field.type !== 'enum' ? 1 : 0
                                delegate: Input {
                                    name: fieldBox.fname
                                    type: fieldBox.field.type === 'int' || fieldBox.field.type === 'float'
                                          ? Input.Number : Input.Text
                                    value: root.formOrig[fieldBox.fname]
                                    disabled: !!fieldBox.field.readOnly
                                    onValueChanged: root.formVals[fieldBox.fname] = value
                                }
                            }
                            // bool
                            Repeater {
                                model: fieldBox.field.type === 'bool' ? 1 : 0
                                delegate: Input {
                                    name: fieldBox.fname
                                    type: Input.Checkbox
                                    checked: root.formOrig[fieldBox.fname] === true
                                    disabled: !!fieldBox.field.readOnly
                                    onCheckedChanged: root.formVals[fieldBox.fname] = checked
                                }
                            }
                            // enum
                            Repeater {
                                model: fieldBox.field.type === 'enum' ? 1 : 0
                                delegate: Select {
                                    attrs: ({ name: fieldBox.fname })
                                    value: root.formOrig[fieldBox.fname]
                                    disabled: !!fieldBox.field.readOnly
                                    onValueChanged: root.formVals[fieldBox.fname] = value
                                    Repeater {
                                        // An unset enum (add, no default) gets a blank choice
                                        // (Option.value is `var`: "" reaches the DOM as value="").
                                        model: (root.formOrig[fieldBox.fname] === "" ? [""] : [])
                                               .concat(fieldBox.field.values || [])
                                        delegate: Option { value: modelData; text: modelData }
                                    }
                                }
                            }
                            Small {
                                classes: ["cliweb-fielderr"]
                                visible: fieldBox.err !== ""
                                text: fieldBox.err
                            }
                        }
                    }
                    P {
                        classes: ["cliweb-formerr"]
                        visible: root.formErr !== ""
                        text: root.formErr
                    }
                    Button { classes: ["cliweb-submit"]; text: "ok"; onClicked: root.submitForm() }
                    Button { classes: ["cliweb-cancel"]; text: "cancel"; onClicked: root.closeForm() }
                }
            }

            // Verb / export / remove output.
            Pre {
                classes: ["cliweb-output", root.outOk ? "ok" : "err"]
                visible: root.outText !== ""
                text: root.outText
            }

            // container: child index — links keep the URL the navigation model.
            Div {
                visible: !!root.current && root.current.kind === 'container'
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
