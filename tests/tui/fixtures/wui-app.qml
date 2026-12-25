// The Wui fixture the rung-1 tests drive (tests/tui/test-wui-rung1.sh): one of
// each mechanism — a bound text, a handled and an unhandled button, an
// input-owned value with a discrete Enter event, a checkbox, visibility, a
// disabled control, a child the server destroys, sanitized `html`, a server
// write that lands while the browser is away (resume), and the viewer count
// (broadcast), and a subtree that changes while the browser is away (adopt-and-
// patch on resume: one child swapped, a hooked sibling kept), and element
// `styles` merged into <head> before Page.stylesheets, and `var` props whose
// ""/0 are values, not absence (§9.17).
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
    property bool away: false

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
        // Element.styles: the victim and the survivor share one sheet; the
        // victim's own sheet must leave <head> with it, the shared one stay.
        Span { id: victim; attrs: ({ "data-k": "victim" }); text: "doomed"; styles: ["victim.css", "shared.css"] }
        Span { text: "survivor"; styles: ["shared.css"] }
    }
    Button { attrs: ({ "data-k": "kill" }); text: "kill"; onClicked: victim.destroy() }
    Small { attrs: ({ "data-k": "who" }); text: "principal=" + page.principal }
    Small { attrs: ({ "data-k": "viewers" }); text: "viewers=" + page.viewers }
    P {
        attrs: ({ "data-k": "rich" })
        text: "lead "
        html: page.clicks >= 5 ? "<i>changed</i>"
            : "<b>bold</b> <script>alert(1)</script><img src=x onerror=alert(1)>"
            + "<a href=\"javascript:alert(1)\" onclick=\"x()\">bad</a> "
            + "<a href=\"https://example.com/?a=1&amp;b=2\" class=\"ext\">ok</a> &lt;3 <em>a<i>b</em>c"
        Span { text: "child" }
    }
    Span { attrs: ({ "data-k": "esc" }); html: "<b>" + escapeHtml(page.entered) + "</b>" }
    Timer { id: later; interval: 300; onTriggered: { page.draft = "server"; page.away = true } }
    Div {
        attrs: ({ "data-k": "swap" })
        hook: "keeper"
        // classes back to the default ([]) — the re-dump omits it altogether
        Span { attrs: ({ "data-k": "keep" }); text: page.away ? "kept, updated" : "kept"; classes: page.away ? [] : ["was"] }
        Repeater {
            model: page.away ? [{ k: "in" }, { k: "b" }, { k: "a" }] : [{ k: "out" }, { k: "a" }, { k: "b" }]
            keyField: "k"                        // keyed: a swap is an rm + an ins, not a patch
            delegate: Span { attrs: ({ "data-k": "swap-" + modelData.k }); text: modelData.k }
        }
    }
    Button { attrs: ({ "data-k": "later" }); text: "later"; onClicked: later.start() }
    // A Save button reading ANOTHER node's input-owned value: the click must
    // arrive after that input's pending (debounced) write-back.
    property string saved: ""
    Button { attrs: ({ "data-k": "save" }); text: "save"; onClicked: page.saved = page.draft }
    Span { attrs: ({ "data-k": "saved" }); text: page.saved }
    // §9.17: value "" is value="" (submits ""), an unset value has no
    // attribute (submits the text); tabIndex 0 is not tabIndex unset.
    Select {
        attrs: ({ "data-k": "pick" })
        Option { attrs: ({ "data-k": "opt-blank" }); value: ""; text: "(none)" }
        Option { attrs: ({ "data-k": "opt-text" }); text: "plain" }
        Option { attrs: ({ "data-k": "opt-x" }); value: "x"; text: "ex" }
    }
    Div { attrs: ({ "data-k": "tab0" }); tabIndex: 0; text: "focusable" }
    // A handler connected and cut while the page is shown.
    function answer() { late.text += "!" }
    Button { id: late; attrs: ({ "data-k": "late" }); text: "late" }
    Button { attrs: ({ "data-k": "arm" }); text: "arm"; onClicked: late.clicked.connect(page.answer) }
    Button { attrs: ({ "data-k": "disarm" }); text: "disarm"; onClicked: late.clicked.disconnect(page.answer) }
}
