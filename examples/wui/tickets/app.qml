// A ticket system for some colleagues: a web application with a database, users, an address
// for every ticket, and changes that show in all tabs at once.
//
//   qorejs --serve-web examples/wui/tickets/app.qml --web-root examples/wui/tickets/web \
//          --shared-state examples/wui/tickets/tickets.qml
//
// Everybody is "guest" then, and the tickets are gone with the server. With two users to
// log in as (the tokens are "a" and "b"), and a file:
//
//   TICKETS_DB=/tmp/tickets.db QOREJS_REMOTE_TOKENS=ada:a,ben:b qorejs --serve-web ...
//
// Behind Apache or nginx, whose login gives the name: docs/wui/deploy.md.
//
//   tickets.qml       the data and the rules, one instance for all tabs
//   app.qml           this: which page is shown, one instance per tab, as those below
//   TicketList.qml    the list, with a filter that is in the address
//   TicketView.qml    a ticket and its comments
//   TicketForm.qml    title and text, for a new ticket and for a change
//
// Where things are kept: the tickets in the database, the page and the filter in the
// address, a half-written comment in this instance. So a restart costs nobody more than
// that comment.
import QtQml
import Wui
import State

Page {
    id: page
    title: "Tickets (" + tickets.openCount + ")"
    stylesheets: ["tickets.css"]

    readonly property string user: principal || "guest"

    Router { id: router; mode: Router.Path }
    Tickets { id: tickets }

    Header {
        H1 { A { href: "/"; text: "Tickets" } }
        Span { classes: ["quiet"]; text: tickets.openCount + " open" }
        Span { classes: ["user"]; text: page.user }
        A { classes: ["button"]; href: "/new"; text: "New ticket" }
    }

    Main {
        Route {
            path: "/"
            delegate: TicketList {
                search: router.query.q || ""
                shown: router.query.state || "open"
                // Not a step to go back to for every letter.
                onSearched: (text) => router.replace(at(shown, text))
            }
        }
        Route {
            path: "/ticket/:id"
            delegate: TicketView { ticketId: Number(params.id); user: page.user }
        }
        Route {
            path: "/new"
            delegate: Section {
                id: fresh
                property string problem: ""
                H2 { text: "New ticket" }
                P { classes: ["problem"]; visible: fresh.problem !== ""; text: fresh.problem }
                TicketForm {
                    action: "Create"
                    onSaved: (heading, body) => tickets.create(page.user, heading, body)
                        .then(id => router.replace("/ticket/" + id), e => fresh.problem = e.message)
                    onCancelled: router.navigate("/")
                }
            }
        }
    }
}
