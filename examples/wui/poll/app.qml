// A poll that everybody sees change: the smallest application with a shared state.
//
//   qorejs --serve-web examples/wui/poll/app.qml --web-root examples/wui/poll/web \
//          --shared-state examples/wui/poll/poll.qml
//
// Then open the address in two browser windows. poll.qml has the votes, once for all; this is
// what a browser shows, one instance for each.
import QtQml
import Wui
import State

Page {
    id: page
    title: poll.question
    stylesheets: ["poll.css"]

    // Who logged in. Without a login each tab is a guest of its own.
    readonly property string user: principal || "guest " + Math.ceil(Math.random() * 999)
    property var results: []            // [{ answer, names, share }]

    function reload() { poll.results().then(now => page.results = now) }
    Component.onCompleted: reload()

    // The one of poll.qml, seen from here. Somebody voted, perhaps in another browser:
    Poll { id: poll; onChanged: page.reload() }

    Main {
        H1 { text: poll.question }
        Repeater {
            model: page.results
            keyField: "answer"
            delegate: Button {
                attrs: ({ "aria-pressed": String(modelData.names.includes(page.user)) })
                onClicked: poll.vote(page.user, modelData.answer)

                Strong { text: modelData.answer }
                Span { text: modelData.names.join(", ") }
                Span { classes: ["bar"]; css: ({ width: 100 * modelData.share + "%" }) }
            }
        }
        P { text: poll.total + (poll.total === 1 ? " vote" : " votes") + ", you are " + page.user }
    }
}
