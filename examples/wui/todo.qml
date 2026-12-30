// TodoMVC in Wui:
//
//   qorejs --serve-web examples/wui/todo.qml --web-root examples/wui/web
//
// then http://127.0.0.1:4242/. A double click on a todo edits it. The class names are those of the
// TodoMVC template, so todomvc-app-css fits as well as web/todo.css.
//
// The todos are in this instance, not in localStorage: a reload keeps them, a new tab is empty.
import QtQml
import Wui

Page {
    id: page
    title: "Wui • TodoMVC"
    stylesheets: ["todo.css"]

    property var todos: []                  // [{ id, title, done }]
    property int nextId: 1

    // The filter is the address (#/, #/active, #/completed), so links, back and reload work.
    Router { id: router }
    readonly property string filter:
        router.path === "/active" ? "active" : router.path === "/completed" ? "completed" : "all"

    readonly property var shown:
        filter === "active"    ? todos.filter(t => !t.done)
      : filter === "completed" ? todos.filter(t => t.done)
      :                          todos
    readonly property int remaining: todos.filter(t => !t.done).length

    // A new array each time: a changed one notifies nobody.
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
                // The argument, not `value`, which may be older.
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
                        // Survives, as the delegate does (keyField).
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
                            // `value` is up to date here: the browser sends what was typed first.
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
