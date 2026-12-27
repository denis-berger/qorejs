// The keyed-Repeater fixture (tests/tui/test-wui-rung1.sh, wui-dom-check.js
// `list`): a keyed list between two static siblings, a count model, an
// unkeyed string list, and a delegate that declares `modelData` itself.
import QtQml
import Wui

Page {
    id: page
    title: "list"
    property var rows: [
        { id: 1, title: "one", done: false },
        { id: 2, title: "two", done: false },
        { id: 3, title: "three", done: false },
        { id: 4, title: "four", done: false }
    ]
    property int nextId: 5
    property int n: 2
    property var words: ["alpha", "beta"]
    property string committed: ""

    function setDone(id) { rows = rows.map(r => r.id === id ? Object.assign({}, r, { done: !r.done }) : r) }

    Ul {
        attrs: ({ "data-k": "list" })
        Li { attrs: ({ "data-k": "head" }); text: "head" }
        Repeater {
            id: rep
            model: page.rows
            keyField: "id"
            delegate: Li {
                id: row
                attrs: ({ "data-k": "row" + modelData.id })
                classes: modelData.done ? ["done"] : []
                Span { attrs: ({ "data-k": "label" + modelData.id }); text: index + ":" + modelData.title
                       onDoubleClicked: edit.focus() }
                Input {
                    id: edit
                    attrs: ({ "data-k": "edit" + modelData.id })
                    onEnterPressed: (text) => page.committed = modelData.id + "=" + text
                }
            }
        }
        Li { attrs: ({ "data-k": "tail" }); text: "tail" }
    }

    Button { attrs: ({ "data-k": "toggle1" }); onClicked: page.setDone(1) }
    Button { attrs: ({ "data-k": "remove3" }); onClicked: page.rows = page.rows.filter(r => r.id !== 3) }
    Button { attrs: ({ "data-k": "reverse" }); onClicked: page.rows = page.rows.slice().reverse() }
    Button { attrs: ({ "data-k": "add" })
             onClicked: page.rows = page.rows.concat({ id: page.nextId++, title: "new", done: false }) }
    Button { attrs: ({ "data-k": "dup" })
             onClicked: page.rows = page.rows.concat({ id: 2, title: "dup", done: false }) }
    Span { attrs: ({ "data-k": "committed" }); text: page.committed }

    Div {
        attrs: ({ "data-k": "count" })
        Repeater { model: page.n; delegate: Span { required property var modelData; text: "n" + modelData } }
    }
    Button { attrs: ({ "data-k": "more" }); onClicked: page.n++ }

    Ol {
        attrs: ({ "data-k": "words" })
        Repeater {
            model: page.words
            delegate: Li {
                required property string modelData
                required property int index
                text: index + "=" + modelData
            }
        }
    }
    Button { attrs: ({ "data-k": "push" }); onClicked: page.words = page.words.concat("gamma") }
}
