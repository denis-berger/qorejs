// The Wui fixture the rung-1 tests drive (tests/tui/test-wui-rung1.sh): one of
// each mechanism — a bound text, a handled and an unhandled button, an
// input-owned value with a discrete Enter event, a checkbox, visibility, a
// disabled control, and a child the server destroys.
import QtQml
import Wui

Page {
    id: page
    title: "fixture"
    stylesheets: ["app.css"]
    property int clicks: 0
    property string draft: "seed"
    property string entered: ""
    property bool flag: false

    H1 { attrs: ({ "data-k": "title" }); text: "clicks=" + page.clicks + " draft=" + page.draft }
    Button { attrs: ({ "data-k": "inc" }); text: "inc"; onClicked: page.clicks++ }
    Button { attrs: ({ "data-k": "inert" }); text: "inert" }
    Button { attrs: ({ "data-k": "locked" }); text: "locked"; disabled: true; onClicked: page.clicks += 100 }
    Input {
        attrs: ({ "data-k": "draft" })
        value: page.draft
        onValueChanged: page.draft = value
        onEnterPressed: (text) => { page.entered = text; page.draft = "" }
    }
    Input {
        attrs: ({ "data-k": "flag" })
        type: Input.Checkbox
        checked: page.flag
        onCheckedChanged: page.flag = checked
    }
    P { attrs: ({ "data-k": "shown" }); visible: page.flag; classes: ["note", "big"]; text: "flag is on" }
    Span { attrs: ({ "data-k": "entered" }); text: page.entered; css: ({ color: "red" }) }
    Div {
        attrs: ({ "data-k": "box" })
        Span { id: victim; attrs: ({ "data-k": "victim" }); text: "doomed" }
        Span { text: "survivor" }
    }
    Button { attrs: ({ "data-k": "kill" }); text: "kill"; onClicked: victim.destroy() }
    Small { attrs: ({ "data-k": "who" }); text: "principal=" + page.principal }
}
