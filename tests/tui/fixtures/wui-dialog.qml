// Modal confirm (plans/020-wui.md §9.15a), driven by wui-dom-check.js dialog.
// Served under --broadcast so one mode covers both routings: the modal that
// answers a viewer's click opens on that viewer only (acting-peer), while a
// document-initiated showModal() — a delegate's Component.onCompleted, before
// the node is in any browser — is broadcast after the first peer's dump. A
// showModal() on a non-dialog is an author error: warned, refused, harmless.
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
