// Client hooks (plans/020-wui.md §9.8a), driven by wui-dom-check.js hooks /
// hooks-hostile: a hooked node whose props and children change, a signal the
// document declares for the hook (and some it must NOT reach), push() before
// and after the node is in the browser, a hook registered late, and a hooked
// node the server removes.
import QtQml
import Wui

Page {
    id: page
    title: "hooks"
    scripts: ["hooks.js"]
    property int n: 0
    property var got: null
    property bool bad: false
    property bool showDoomed: true
    property bool showMods: true
    property var items: [1]

    Div {
        id: probe
        attrs: ({ "data-k": "probe" })
        hook: "probe"
        text: "n=" + page.n
        property int dummy: 0
        signal poked(var data)
        signal ignored(var data)                 // declared, no handler
        signal twoArgs(var a, var b)             // not hook-shaped
        signal typed(string s)                   // not hook-shaped
        onPoked: (data) => { page.got = data; page.n++ }
        onTwoArgs: (a, b) => page.bad = true
        onTyped: (s) => page.bad = true
        onClicked: page.bad = true               // a schema event, not a hook signal
        onDummyChanged: page.bad = true          // a property NOTIFY
        onChildElementsChanged: page.bad = true  // a C++ signal (probe's children never change)
    }
    Div {
        attrs: ({ "data-k": "list" })
        hook: "probe"
        Repeater {
            model: page.items
            delegate: Span { text: "item" + modelData }
        }
    }
    Div { attrs: ({ "data-k": "plain" }); signal poked(var data); onPoked: (data) => page.bad = true }
    Div { attrs: ({ "data-k": "late" }); hook: "late" }
    Div {
        attrs: ({ "data-k": "fresh-box" })
        Repeater {
            model: page.showDoomed ? ["d"] : []
            // push() from Component.onCompleted: the node is not in the browser
            // yet — sent right after its insertion.
            delegate: Span {
                attrs: ({ "data-k": "doomed" })
                hook: "probe"
                Component.onCompleted: push("hello", { early: true })
            }
        }
    }
    P { attrs: ({ "data-k": "got" }); text: "got=" + JSON.stringify(page.got) + " bad=" + page.bad }
    // §9.14 Element.scripts: both name mod1.js (a src loads once), and one
    // lives in a toggle so its element can leave — the script element stays
    // (a script cannot be unloaded).
    Div { attrs: ({ "data-k": "mod1" }); scripts: ["mod1.js"] }
    Div {
        attrs: ({ "data-k": "modbox" })
        Repeater {
            model: page.showMods ? ["m"] : []
            delegate: Div { scripts: ["mod1.js", "mod2.js"] }
        }
    }
    Button { attrs: ({ "data-k": "ping" }); text: "ping"; onClicked: probe.push("ping", { n: page.n, list: [1, 2] }) }
    Button { attrs: ({ "data-k": "grow" }); text: "grow"; onClicked: page.items = page.items.concat([page.items.length + 1]) }
    Button { attrs: ({ "data-k": "drop" }); text: "drop"; onClicked: page.showDoomed = !page.showDoomed }
    Button { attrs: ({ "data-k": "mods" }); text: "mods"; onClicked: page.showMods = !page.showMods }
}
