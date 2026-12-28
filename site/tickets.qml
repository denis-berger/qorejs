// The tickets: ONE instance for both browsers, as for all tabs of a server (--shared-state).
// This is the only file here that is not the one of examples/wui/tickets/. That has an SQLite
// database, and this an array, since there is no database in a browser. The rules are the same.
//
// What does not start with `_` can be called by the app; the browser never gets here. So the
// app says who is asking (`user`), and what that user may do is decided here and not by the
// buttons somebody sees.
//
// Every write ends with changed(id): that is how the other browser learns of it.
import QtQml

QtObject {
    id: root
    property int openCount: 0           // mirrored: every tab has it without asking
    signal changed(int id)

    property var _tickets: []           // the newest last; id is the place in it, from 1
    property int _comments: 0           // how many there are: the id of the last one

    Component.onCompleted: {
        var door = create("ada", "The front door does not close", "Since the storm. It has to be pulled hard.");
        create("ben", "Coffee machine: “error 7”", "It says that and stops.\nSwitching it off and on helps for a day.");
        setOpen("ben", create("ada", "New light for the stairs", ""), false);
        comment("ben", door, "I will have a look on Monday.");
    }

    // --- reading ---------------------------------------------------------------------
    function find(search, state) {      // state: "open", "closed" or "all"
        return _tickets
            .filter(t => (state === "all" || t.state === state) && t.title.toLowerCase().includes(search.toLowerCase()))
            .map(t => ({ id: t.id, title: t.title, author: t.author, state: t.state, created: t.created,
                         comments: t.comments.length }))
            .reverse().slice(0, 100);
    }
    function get(id) { return _tickets[id - 1] || null }    // null: there is no such ticket

    // --- writing: a promise of the caller, rejected with a message for the user ---------
    function create(user, title, text) {
        var ticket = { id: _tickets.length + 1, title: _title(title), text: _text(text), author: _known(user),
                       state: "open", created: Date.now(), version: 1, comments: [] };
        _tickets.push(ticket);
        return _done(ticket.id);
    }
    // `version` is the one the user began with: whoever saves second does not undo the
    // work of the first without knowing.
    function edit(user, id, version, title, text) {
        var ticket = _existing(id);
        if (ticket.author !== _known(user)) throw new Error("Only " + ticket.author + " can change this ticket.");
        if (ticket.version !== version) throw new Error("This ticket was changed while you were writing.");
        Object.assign(ticket, { title: _title(title), text: _text(text), version: version + 1 });
        return _done(id);
    }
    function setOpen(user, id, open) {
        _known(user);
        _existing(id).state = open ? "open" : "closed";
        return _done(id);
    }
    function comment(user, id, text) {
        var ticket = _existing(id);
        if (!_text(text)) throw new Error("There is nothing in this comment.");
        ticket.comments.push({ id: _comments + 1, text: _text(text), author: _known(user), created: Date.now() });
        _comments++;
        return _done(id);
    }

    // --- inside ------------------------------------------------------------------------
    function _known(user) {
        if (!user) throw new Error("Log in first.");
        return user;
    }
    function _existing(id) {
        var ticket = get(id);
        if (!ticket) throw new Error("There is no ticket " + id + ".");
        return ticket;
    }
    function _title(s) {
        s = String(s).trim();
        if (!s) throw new Error("A ticket needs a title.");
        if (s.length > 200) throw new Error("The title is too long.");
        return s;
    }
    function _text(s) {
        s = String(s).trim();
        if (s.length > 20000) throw new Error("The text is too long.");
        return s;
    }
    function _done(id) {
        openCount = _tickets.filter(t => t.state === "open").length;
        changed(id);
        return id;
    }
}
