// lib/cli-view.qml — schema-driven TUI projection of a CLI core (step 6).
//
// The second front-end over the CLI model (lib/cli.js), after the line host
// (cli-tui.qml). Where the line host is a 1-row InlineRegion driving
// prompt/dispatch/complete (request/response, never subscribes), this is a
// fullscreen Screen that walks the WHOLE command tree with no line grammar:
//
//   container   → Tui.Tree node (drill in)
//   resource    → Tui.Table (rows = exec('print'), columns from node.schema)
//   singleton   → same Table (a 1-row resource, per cli.js)
//   set / add   → modal Popup form, one widget per schema field type
//
// Live refresh: core.subscribe(path, refresh) pushes out-of-band changes (a
// qobject NOTIFY signal fires for any write — CLI `set` or direct JS alike);
// `r` re-reads manually; opts.pollMs (passed via runView) adds a poll Timer for
// pull-only backends (array/sql/live have no onChanged). Loaded by cli.runView
// (createComponent + createObject({core,startPath,pollMs}) + setInterval pin),
// the sibling of runTui. qorejs-only (needs a TTY).
import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property var core: null
    property string startPath: "/"
    property int pollMs: 0

    // Current right-pane target.
    property string currentPath: "/"
    property var current: null          // the resolved node
    property var unsub: null            // current core.subscribe handle

    // Modal form state (set/add share one Popup).
    property var formSchema: []
    property var formValues: ({})
    property var formErrors: ({})
    property string formTitle: ""
    property string formSelector: ""    // resource set only
    property var submitCb: null         // (values) -> envelope

    // ---- navigation Tree model: walk core.root once ------------------------
    function buildTreeModel(node, accPath) {
        // accPath = absolute path of `node` ("/" for root).
        var entry = { label: node.name === "" ? "/" : node.name, data: accPath, expanded: true }
        if (node.kind === 'container' && node.children) {
            entry.children = []
            var keys = Object.keys(node.children)
            for (var i = 0; i < keys.length; i++) {
                var chPath = accPath === "/" ? "/" + keys[i] : accPath + "/" + keys[i]
                entry.children.push(buildTreeModel(node.children[keys[i]], chPath))
            }
        }
        return entry
    }

    // ---- column defs + styled items from a node's schema -------------------
    function widthFor(field) {
        var n = field.name.length
        return (n > 8 ? n : 8) + 2
    }
    function schemaCols(schema) {
        var out = []
        for (var i = 0; i < schema.length; i++) {
            var f = schema[i]
            out.push({ header: f.name, width: widthFor(f), key: f.name })
        }
        return out
    }
    // Bool cells tint green/red (true/false) to match the line renderer's
    // open-q #8 coloring — the per-cell-styling Table feature in action. Other
    // cells stay plain (Table stringifies them).
    function styledItems(items, schema) {
        var boolFields = {}
        for (var i = 0; i < schema.length; i++)
            if (schema[i].type === 'bool') boolFields[schema[i].name] = true
        var out = []
        for (var r = 0; r < items.length; r++) {
            var row = items[r]
            var copy = {}
            var keys = Object.keys(row)
            for (var k = 0; k < keys.length; k++) {
                var key = keys[k]
                if (boolFields[key]) {
                    var v = row[key]
                    copy[key] = { text: v ? "true" : "false", fg: v ? 0x00FF00 : 0xFF0000 }
                } else {
                    copy[key] = row[key]
                }
            }
            out.push(copy)
        }
        return out
    }

    function selectNode(path) {
        root.currentPath = path
        root.current = core.node(path)
        if (root.unsub) { root.unsub(); root.unsub = null }
        refresh()
        if (root.current && (root.current.kind === 'resource' || root.current.kind === 'singleton'))
            root.unsub = core.subscribe(path, refresh)
    }

    function refresh() {
        if (!root.current) return
        var k = root.current.kind
        if (k === 'resource' || k === 'singleton') {
            var env = core.exec(root.currentPath, 'print', {})
            if (env && env.ok) {
                tbl.columns = schemaCols(root.current.schema)   // fresh arrays (setters guard on ==)
                tbl.model = styledItems(env.items, root.current.schema)
                tbl.currentIndex = 0
                detailHint.text = ""
            } else {
                tbl.model = []
                detailHint.text = env && env.errors ? env.errors[0].msg : "(print failed)"
            }
        } else if (k === 'container') {
            tbl.model = []
            tbl.columns = [{ header: "child", width: 16, key: "name" }]
            var kids = root.current.children ? Object.keys(root.current.children) : []
            detailHint.text = "container — " + kids.length + " child" + (kids.length === 1 ? "" : "s") +
                               " (select one in the tree)"
        }
    }

    // ---- modal form: set / add ---------------------------------------------
    function openSetForm() {
        if (!root.current) return
        var schema = root.current.schema
        // Read the RAW item (exec('print')), not tbl.currentItem: the table
        // holds styled rows (bool -> {text,fg}), which would corrupt the form
        // values and fail validation on submit.
        var env = core.exec(root.currentPath, 'print', {})
        var items = (env && env.ok) ? env.items : []
        var row = items[tbl.currentIndex] || ({})
        var vals = ({})
        for (var i = 0; i < schema.length; i++) { var n = schema[i].name; vals[n] = row ? row[n] : undefined }
        root.formSchema = schema.filter(function (f) { return !f.readOnly })
        root.formValues = vals
        root.formErrors = ({})
        root.formTitle = "set " + root.currentPath
        root.formSelector = root.current.kind === 'resource' ? String(tbl.currentIndex) : ""
        root.submitCb = function (v) {
            var opts = root.current.kind === 'resource'
                ? { selector: root.formSelector, params: v }
                : { params: v }
            return core.exec(root.currentPath, 'set', opts)
        }
        formPopup.open = true
    }

    function openAddForm() {
        if (!root.current || root.current.kind !== 'resource') return
        var schema = root.current.schema
        root.formSchema = schema.filter(function (f) { return !f.readOnly })
        var vals = ({})
        for (var i = 0; i < schema.length; i++) { var n = schema[i].name; vals[n] = schema[i]['default'] }
        root.formValues = vals
        root.formErrors = ({})
        root.formTitle = "add " + root.currentPath
        root.submitCb = function (v) { return core.exec(root.currentPath, 'add', { params: v }) }
        formPopup.open = true
    }

    function submitForm() {
        var v = ({})
        var s = root.formSchema
        // Omit unset (undefined) values so an add with only the required fields
        // is valid — otherwise an untouched enum arrives as `undefined` and the
        // enum validation rejects it.
        for (var i = 0; i < s.length; i++) {
            var n = s[i].name
            if (root.formValues[n] !== undefined) v[n] = root.formValues[n]
        }
        var env = root.submitCb(v)
        if (env && env.ok) {
            formPopup.open = false
            refresh()
            return
        }
        var errs = ({})
        var generic = ""
        if (env && env.errors) {
            for (var j = 0; j < env.errors.length; j++) {
                var e = env.errors[j]
                if (e.field) errs[e.field] = e.msg
                else if (!generic) generic = e.msg
            }
        }
        if (!Object.keys(errs).length && generic) errs._top = generic
        root.formErrors = errs
    }

    // Mutate IN PLACE (no reassign): a reassign emits the formValues change
    // signal, which re-fires the Input `text:` binding -> textChanged -> this
    // function -> reassign ... a binding loop the moment a field is PRE-FILLED
    // (the set form: text goes "" -> "eth0", which emits). In-place mutation
    // emits nothing, so the binding only runs once at form open (where
    // openSetForm/openAddForm do the one reassign that populates it). submitForm
    // reads the same object, so it still sees every keystroke.
    function setField(name, value) {
        root.formValues[name] = value
    }

    // ---- layout ------------------------------------------------------------
    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 0
        spacing: 0

        Label { text: "  " + root.currentPath; fg: 0x00FFFF; Tui.fillWidth: true }

        Hbox {
            Tui.fillWidth: true
            Tui.flexGrow: 1
            spacing: 1

            // Left: command tree.
            Vbox {
                width: 18
                spacing: 0
                Label { text: "tree"; fg: 0x888888 }
                Tree {
                    id: nav
                    focus: true
                    Tui.flexGrow: 1
                    Tui.fillHeight: true
                    onCurrentIndexChanged: {
                        var nd = nav.currentNode
                        if (nd && nd.data) root.selectNode(nd.data)
                    }
                }
            }

            // Right: detail (table or container hint).
            Vbox {
                Tui.flexGrow: 1
                Tui.fillWidth: true
                Tui.fillHeight: true
                spacing: 0
                Table {
                    id: tbl
                    Tui.flexGrow: 1
                    Tui.fillWidth: true
                    Tui.fillHeight: true
                    onAccepted: root.openSetForm()
                }
                Label { id: detailHint; fg: 0x888888; Tui.fillWidth: true }
            }
        }

        Label {
            text: "Tab pane · Up/Down nav · e set · a add · r refresh · ? help · Ctrl-D quit"
            fg: 0x888888
            Tui.fillWidth: true
        }
    }

    // Global keys: a/r/? + Ctrl-D/Ctrl-C (Tree/Table don't consume plain letters).
    // Global keys: e/a/r/? are single-letter verbs that work regardless of pane
    // focus (Tree/Table don't consume plain letters), so the user needn't Tab to
    // the table to edit. Tab still toggles the pane for Up/Down row navigation.
    onKeyPressed: function (key, text) {
        if (key === 0x04) { Qt.quit(); return }             // Ctrl-D
        if (formPopup.open || helpPopup.open) return        // an open popup owns the keys
        if (text === 'a') root.openAddForm()
        else if (text === 'e') root.openSetForm()
        else if (text === 'r') root.refresh()
        else if (text === '?') helpPopup.open = true
        else if (text === '\t') {                            // Tab: toggle tree <-> table
            root.pane = (root.pane === 'tree') ? 'table' : 'tree'
            if (root.pane === 'tree') nav.focus = true; else tbl.focus = true
        }
    }
    onInterrupted: Qt.quit()

    property string pane: "tree"

    // ---- help popup --------------------------------------------------------
    Popup {
        id: helpPopup
        open: false
        modal: true; dim: true; closeOnEscape: true; closeOnClickOutside: true
        width: 50; height: 11
        border: true; borderTitle: "help"
        Vbox {
            Tui.fillWidth: true; Tui.fillHeight: true; padding: 1
            Label { text: "Tab     cycle tree <-> table" }
            Label { text: "e       edit current row (set)" }
            Label { text: "a       add a row (resource)" }
            Label { text: "r       refresh (or auto via push)" }
            Label { text: "Ctrl-D  quit" }
        }
    }

    // ---- set/add form popup ------------------------------------------------
    // One widget stack per field, toggled by `visible` (avoids Loader/context
    // uncertainty in V4). Widgets write through setField() so submit reads one
    // map. readOnly fields are filtered out before open.
    Popup {
        id: formPopup
        open: false
        modal: true; dim: true; closeOnEscape: true
        width: 64
        height: Math.min(root.rows - 2, root.formSchema.length * 2 + 5)
        border: true; borderTitle: root.formTitle
        onClosed: { root.submitCb = null }

        Vbox {
            Tui.fillWidth: true; Tui.fillHeight: true; padding: 1; spacing: 1

            Repeater {
                id: formRepeater
                model: root.formSchema.length
                delegate: Vbox {
                    property var field: root.formSchema[index]
                    spacing: 0
                    Hbox {
                        Label { width: 16; text: field.name + (field.required ? " *" : "") ; fg: 0xCCCCCC }
                        Input {
                            visible: field.type !== 'bool' && field.type !== 'enum'
                            width: 40
                            focus: true
                            text: root.formValues[field.name] !== undefined ? String(root.formValues[field.name]) : ""
                            // Sync every keystroke (not on Enter) so a value
                            // typed then submitted via the OK button — without a
                            // field-committing Enter — still lands. Matches the
                            // Checkbox/List delegates (onToggled/onCurrentIndex
                            // Changed). Enter is a no-op commit here (text is
                            // already current); only OK submits.
                            onTextChanged: root.setField(field.name, text)
                        }
                        Checkbox {
                            visible: field.type === 'bool'
                            focus: true
                            checked: !!root.formValues[field.name]
                            text: checked ? "true" : "false"
                            onToggled: root.setField(field.name, checked)
                        }
                        List {
                            visible: field.type === 'enum'
                            width: 40
                            focus: true
                            model: field.values || []
                            currentIndex: Math.max(0, (field.values || []).indexOf(root.formValues[field.name]))
                            onCurrentIndexChanged: root.setField(field.name, currentItem)
                        }
                    }
                    Label {
                        fg: 0xFF5555
                        visible: !!root.formErrors[field.name]
                        text: root.formErrors[field.name] ? "  " + root.formErrors[field.name] : ""
                    }
                }
            }

            Label { fg: 0xFF5555; visible: !!root.formErrors._top; text: root.formErrors._top ? root.formErrors._top : "" }

            Hbox {
                spacing: 2
                Button { text: "OK"; focus: true; onClicked: root.submitForm() }
                Button { text: "Cancel"; focus: true; onClicked: formPopup.open = false }
            }
        }
    }

    // Optional poll for pull-only backends (array/sql/live have no onChanged).
    Timer {
        interval: root.pollMs > 0 ? root.pollMs : 1000
        repeat: true; running: root.pollMs > 0
        onTriggered: root.refresh()
    }

    // Flat (DFS, all-expanded) index of a path in the nav model — mirrors the
    // Tree's row order, so landing the cursor there drives selectNode via
    // onCurrentIndexChanged. Computed from our own model (which carries `data`),
    // since Tui.Tree.visibleRows() strips `data`.
    function flatIndexOf(model, path) {
        var idx = -1
        function walk(nodes) {
            for (var i = 0; i < nodes.length; i++) {
                idx++
                if (nodes[i].data === path) return true
                if (nodes[i].children && nodes[i].children.length)
                    if (walk(nodes[i].children)) return true
            }
            return false
        }
        walk(model)
        return idx < 0 ? 0 : idx
    }

    Component.onCompleted: {
        var m = [root.buildTreeModel(root.core.root, "/")]
        nav.model = m
        nav.currentIndex = root.flatIndexOf(m, root.startPath)
    }
}
