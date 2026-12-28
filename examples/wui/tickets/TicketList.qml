import QtQml
import Wui
import State

// The tickets that match. What is searched for comes from the address and goes there.
Section {
    id: list
    property string search: ""
    property string shown: "open"           // "open", "closed" or "all"
    property var rows: null                 // null: no answer yet
    signal searched(string text)

    function at(state, text) { return "/?state=" + state + (text ? "&q=" + encodeURIComponent(text) : "") }

    // callLater(): several reasons in one turn are one question.
    function reload() { tickets.find(search, shown).then(found => list.rows = found) }
    onSearchChanged: Qt.callLater(reload)
    onShownChanged: Qt.callLater(reload)
    Component.onCompleted: Qt.callLater(reload)

    Tickets { id: tickets; onChanged: Qt.callLater(list.reload) }

    Nav {
        Repeater {
            model: ["open", "closed", "all"]
            delegate: A {
                href: list.at(modelData, list.search)
                classes: list.shown === modelData ? ["on"] : []
                text: modelData.charAt(0).toUpperCase() + modelData.slice(1)
            }
        }
        Input {
            type: Input.Search
            placeholder: "Search in titles"
            attrs: ({ "aria-label": "Search in titles" })
            value: list.search
            onValueChanged: if (value !== list.search) list.searched(value)
        }
    }
    Ul {
        classes: ["tickets"]
        Repeater {
            model: list.rows || []
            keyField: "id"
            delegate: Li {
                A { href: "/ticket/" + modelData.id; text: modelData.title }
                Span { classes: ["state", modelData.state]; text: modelData.state }
                Small {
                    text: "#" + modelData.id + " by " + modelData.author
                          + (modelData.comments ? ", " + modelData.comments + (modelData.comments === 1 ? " comment" : " comments") : "")
                }
            }
        }
    }
    P { classes: ["quiet"]; visible: list.rows !== null && list.rows.length === 0; text: "No tickets here." }
}
