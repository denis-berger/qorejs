// showModal() with --broadcast (plans/020-wui.md §9.15a): in a click it is for whoever clicked, by the
// document for all, also before the element is in any browser. For what is no dialog it is a
// warning.
import QtQml
import Wui

Page {
    id: page
    title: "dialog"
    property string state: "idle"
    property int cancels: 0

    Div {
        attrs: ({ "data-k": "box" })
        Button { attrs: ({ "data-k": "open" }); text: "open"; onClicked: confirm.showModal() }
    }
    Dialog {
        id: confirm
        attrs: ({ "data-k": "confirm" })
        P { text: "Sure?" }
        Button { attrs: ({ "data-k": "cancel" }); text: "Cancel"; onClicked: confirm.close() }
        Button { attrs: ({ "data-k": "ok" }); text: "OK"
                 onClicked: { page.state = "done"; confirm.close() } }
        onCancelled: page.cancels++
        // Escape reaches the browser as cancel + close with state untouched.
        onClosed: page.state = (page.state === "done") ? page.state : "closed"
    }
    Repeater {
        model: 1
        delegate: Dialog {
            attrs: ({ "data-k": "early" })
            Component.onCompleted: showModal()   // pre-dump: sent right after its insertion
        }
    }
    Div {
        attrs: ({ "data-k": "abuse" })
        Component.onCompleted: showModal()       // author error: refused, no crash
    }
    P { attrs: ({ "data-k": "state" })
        text: "state=" + page.state + " cancels=" + page.cancels }
}
