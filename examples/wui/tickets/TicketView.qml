import QtQml
import Wui
import State

// One ticket. It follows what others do to it, and only to it.
Article {
    id: view
    property int ticketId: 0
    property string user: ""
    property var ticket: null
    property bool missing: false
    property int editing: 0                 // the version that is being changed, or 0
    property string problem: ""

    function reload() {
        tickets.get(ticketId).then(found => {
            view.ticket = found;
            view.missing = !found;
        });
    }
    // From one ticket to another this instance stays (Route), and nothing else should.
    onTicketIdChanged: {
        editing = 0;
        problem = "";
        draft.value = "";
        Qt.callLater(reload);
    }
    Tickets { id: tickets; onChanged: (id) => { if (id === view.ticketId) Qt.callLater(view.reload) } }

    function attempt(promise, done) {
        problem = "";
        promise.then(done || (() => {}), e => view.problem = e.message);
    }
    // In the time zone of the server, since the text is made here.
    function when(ms) { return new Date(ms).toLocaleString(Qt.locale(), "yyyy-MM-dd hh:mm") }

    P { visible: view.missing; text: "There is no ticket " + view.ticketId + "." }
    P { classes: ["problem"]; visible: view.problem !== ""; text: view.problem }

    Section {
        visible: view.ticket !== null && !view.editing
        H2 { text: view.ticket ? view.ticket.title : "" }
        P {
            classes: ["quiet"]
            Span { classes: ["state", view.ticket ? view.ticket.state : ""]; text: view.ticket ? view.ticket.state : "" }
            Span { text: view.ticket ? " #" + view.ticket.id + " by " + view.ticket.author + ", " + view.when(view.ticket.created) : "" }
        }
        P { classes: ["text"]; text: view.ticket ? view.ticket.text : "" }
        Div {
            classes: ["actions"]
            Button {
                visible: view.ticket !== null && view.ticket.author === view.user
                text: "Edit"
                onClicked: view.editing = view.ticket.version
            }
            Button {
                readonly property bool open: view.ticket !== null && view.ticket.state === "open"
                text: open ? "Close ticket" : "Open again"
                onClicked: view.attempt(tickets.setOpen(view.user, view.ticketId, !open))
            }
        }
    }

    // A form that is made for each edit begins with what the ticket has then.
    Repeater {
        model: view.editing ? 1 : 0
        delegate: TicketForm {
            Component.onCompleted: { heading = view.ticket.title; body = view.ticket.text }
            onSaved: (heading, body) =>
                view.attempt(tickets.edit(view.user, view.ticketId, view.editing, heading, body), () => view.editing = 0)
            onCancelled: { view.editing = 0; view.problem = "" }
        }
    }

    Section {
        visible: view.ticket !== null
        Ol {
            classes: ["comments"]
            Repeater {
                model: view.ticket ? view.ticket.comments : []
                keyField: "id"
                delegate: Li {
                    Strong { text: modelData.author }
                    Small { text: view.when(modelData.created) }
                    P { classes: ["text"]; text: modelData.text }
                }
            }
        }
        Form {
            onSubmitted: view.attempt(tickets.comment(view.user, view.ticketId, draft.value), () => draft.value = "")
            Label { htmlFor: "comment"; text: "Comment" }
            Textarea { id: draft; attrs: ({ id: "comment", rows: 3 }) }
            Div { classes: ["actions"]; Button { classes: ["button"]; text: "Add comment" } }
        }
    }
}
