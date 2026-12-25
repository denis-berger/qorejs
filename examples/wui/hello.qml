// A first Wui app: `qorejs --serve-web examples/wui/hello.qml --web-root examples/wui/web`
// then open http://127.0.0.1:4242/. Every browser tab gets its own instance.
import QtQml
import Wui

Page {
    id: page
    title: "Hello, Wui"
    stylesheets: ["hello.css"]

    // Plain QML properties ARE the state.
    property int clicks: 0
    property string name: ""
    property bool shout: false
    property var log: []

    function note(line) { log = [line].concat(log).slice(0, 5) }

    Main {
        H1 { text: page.shout ? "HELLO, " + (page.name || "WORLD").toUpperCase() + "!"
                              : "Hello, " + (page.name || "world") }

        P {
            Label { htmlFor: "name"; text: "Your name " }
            // The two-way idiom (plans/020-wui.md §9.1a): down by binding, up by
            // writing back. The browser owns the value while you type.
            Input {
                attrs: ({ id: "name" })
                placeholder: "type here"
                value: page.name
                onValueChanged: page.name = value
                // A discrete event carries the value — never read `value` here.
                onEnterPressed: (text) => { page.note("entered " + text); page.name = "" }
            }
        }
        P {
            Label {
                Input { type: Input.Checkbox; checked: page.shout; onCheckedChanged: page.shout = checked }
                Span { text: " shout" }   // `text` would render BEFORE the children
            }
        }
        P {
            Button { text: "Click me"; onClicked: { page.clicks++; page.note("click #" + page.clicks) } }
            Button { text: "Reset"; disabled: page.clicks === 0; onClicked: page.clicks = 0 }
            Span { classes: ["count"]; text: page.clicks + " click" + (page.clicks === 1 ? "" : "s") }
        }
        P { classes: ["hint"]; visible: page.clicks >= 3; text: "That's a lot of clicking." }
        Ul {
            Li { text: page.log[0] || "—" }
            Li { text: page.log[1] || ""; visible: page.log.length > 1 }
            Li { text: page.log[2] || ""; visible: page.log.length > 2 }
        }
        Footer { Small { text: "served by qorejs --serve-web" + (page.principal ? " — you are " + page.principal : "") } }
    }
}
