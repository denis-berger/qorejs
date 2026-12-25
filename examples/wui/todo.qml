// TodoMVC in Wui (plans/020-wui.md §7): `qorejs --serve-web examples/wui/todo.qml
// --web-root examples/wui/web`, then open http://127.0.0.1:4242/.
//
// The markup and class names follow the TodoMVC template, so the upstream
// todomvc-app-css drops in unchanged; web/todo.css is a small stand-in.
// Double-click a todo to edit it in place — the keyed Repeater (§6.5) is what
// lets an edit survive other rows being toggled or removed meanwhile.
//
// One difference from the spec: the todos live in this instance (one per
// browser tab — a reload within the host's grace period resumes it, a new tab
// starts empty) rather than in localStorage.
import QtQml
import Wui

Page {
    id: page
    title: "Wui • TodoMVC"
    stylesheets: ["todo.css"]

    // --- state: plain properties ARE the store ------------------------------
    property var todos: []                  // [{ id, title, done }]
    property int nextId: 1

    // The filter is the URL (#/, #/active, #/completed): links, back/forward
    // and a reload all work without a line of navigation code.
    Router { id: router }
    readonly property string filter:
        router.path === "/active" ? "active" : router.path === "/completed" ? "completed" : "all"

    readonly property var shown:
        filter === "active"    ? todos.filter(t => !t.done)
      : filter === "completed" ? todos.filter(t => t.done)
      :                          todos
    readonly property int remaining: todos.filter(t => !t.done).length

    // Every update reassigns (a mutated array notifies nothing), and V4 has no
    // object spread: Object.assign({}, t, {...}) is the update helper.
    function add(title) {
        title = title.trim()
        if (title) todos = todos.concat({ id: nextId++, title: title, done: false })
    }
    function setDone(id, done) {
        todos = todos.map(t => t.id === id ? Object.assign({}, t, { done: done }) : t)
    }
    function setAll(done) { todos = todos.map(t => Object.assign({}, t, { done: done })) }
    function rename(id, title) {
        title = title.trim()
        if (!title) return remove(id)
        todos = todos.map(t => t.id === id ? Object.assign({}, t, { title: title }) : t)
    }
    function remove(id) { todos = todos.filter(t => t.id !== id) }
    function clearCompleted() { todos = todos.filter(t => !t.done) }

    Section {
        classes: ["todoapp"]

        Header {
            classes: ["header"]
            H1 { text: "todos" }
            Input {
                classes: ["new-todo"]
                placeholder: "What needs to be done?"
                Component.onCompleted: focus()     // the browser's caret starts here
                // The payload, never `value` — and clearing is a deliberate
                // server write, which wins over a focused input.
                onEnterPressed: (text) => { page.add(text); value = "" }
            }
        }

        Section {
            classes: ["main"]
            visible: page.todos.length > 0

            Input {
                attrs: ({ id: "toggle-all" })
                classes: ["toggle-all"]
                type: Input.Checkbox
                checked: page.todos.length > 0 && page.remaining === 0
                onChanged: (value, checked) => page.setAll(checked)
            }
            Label { htmlFor: "toggle-all"; text: "Mark all as complete" }

            Ul {
                classes: ["todo-list"]
                Repeater {
                    model: page.shown
                    keyField: "id"          // without it, a toggle would re-key every row below
                    delegate: Li {
                        id: row
                        // Per-row UI state lives on the delegate: it survives
                        // because the delegate does.
                        property bool editing: false
                        classes: (modelData.done ? ["completed"] : []).concat(editing ? ["editing"] : [])

                        function commit(text) {
                            if (!editing) return
                            editing = false
                            page.rename(modelData.id, text)
                        }

                        Div {
                            classes: ["view"]
                            Input {
                                classes: ["toggle"]
                                type: Input.Checkbox
                                checked: modelData.done
                                onChanged: (value, checked) => page.setDone(modelData.id, checked)
                            }
                            Label {
                                text: modelData.title
                                onDoubleClicked: {
                                    edit.value = modelData.title
                                    row.editing = true
                                    edit.focus()
                                }
                            }
                            Button { classes: ["destroy"]; onClicked: page.remove(modelData.id) }
                        }
                        Input {
                            id: edit
                            classes: ["edit"]
                            onEnterPressed: (text) => row.commit(text)
                            onEscapePressed: row.editing = false
                            // `blurred` carries no payload; reading `value` is
                            // safe HERE because the browser flushes a node's
                            // pending input before relaying its events.
                            onBlurred: row.commit(edit.value)
                        }
                    }
                }
            }
        }

        Footer {
            classes: ["footer"]
            visible: page.todos.length > 0

            Span {
                classes: ["todo-count"]
                html: "<strong>" + page.remaining + "</strong> item" + (page.remaining === 1 ? "" : "s") + " left"
            }
            Ul {
                classes: ["filters"]
                Li { A { href: "#/"; text: "All"; classes: page.filter === "all" ? ["selected"] : [] } }
                Li { A { href: "#/active"; text: "Active"; classes: page.filter === "active" ? ["selected"] : [] } }
                Li { A { href: "#/completed"; text: "Completed"; classes: page.filter === "completed" ? ["selected"] : [] } }
            }
            Button {
                classes: ["clear-completed"]
                visible: page.remaining < page.todos.length
                text: "Clear completed"
                onClicked: page.clearCompleted()
            }
        }
    }

    Footer {
        classes: ["info"]
        P { text: "Double-click to edit a todo" }
        P { text: "Served by qorejs --serve-web" }
    }
}
