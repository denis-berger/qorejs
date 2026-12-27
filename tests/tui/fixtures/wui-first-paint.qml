import QtQml
import Wui
import State

// What is in a page when its content comes from calls to the shared state: the path says
// which. Driven by test-wui-shared-state.sh and wui-dom-check.js `first`.
Page {
    id: page
    Router { id: router; mode: Router.Path }
    Tickets { id: tickets }

    P { text: "count " + tickets.count }
    Route {
        path: "/ticket/:id"
        delegate: P {
            id: ticket
            property string title: "-"
            attrs: ({ "data-k": "ticket" })
            text: "ticket " + title
            Component.onCompleted: tickets.find("").then(rows => ticket.title = rows[params.id - 1].title)
        }
    }
    // An answer that takes a while, and another call that needs it.
    Route {
        path: "/chain"
        delegate: P {
            id: chain
            property int end: 0
            text: "chain " + end
            Component.onCompleted: tickets.slow(1).then(v => v).then(v => tickets.slow(v)).then(v => v).then(v => chain.end = v)
        }
    }
    Route {
        path: "/never"
        delegate: P {
            id: never
            property string title: "-"
            text: "never, but " + title
            Component.onCompleted: {
                tickets.never().then(() => never.title = "it did");
                tickets.find("").then(rows => never.title = rows[0].title);
            }
        }
    }
    // Not the path it was asked for: the document's own decision after an answer.
    Route {
        path: "/moved"
        delegate: P { Component.onCompleted: tickets.find("").then(() => router.replace("/ticket/1")) }
    }
    Route { path: "/none"; delegate: P { text: "nothing asked" } }
}
