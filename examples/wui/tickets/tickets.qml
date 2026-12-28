// The tickets: ONE instance for all tabs (--shared-state), and the only file that knows SQL.
// What does not start with `_` can be called by the app, which is on this server too; the
// browser never gets here. So the app says who is asking (`user`), and what that user may
// do is decided here and not by the buttons somebody sees.
//
//   TICKETS_DB=/var/lib/tickets/tickets.db    the SQLite file, made when it is not there.
//                                             Without it: in memory, with a few to look at
//
// Every write ends with changed(id): that is how the other tabs learn of it.
//
// The demo page has the same rules on an array, since a browser has no database:
// site/tickets.qml. tests/test-wui-tickets-demo.js compares the two.
import QtQml

QtObject {
    id: root
    property int openCount: 0           // mirrored: every tab has it without asking
    signal changed(int id)

    readonly property var _sql: require("qore:sql")
    property var _db: null

    Component.onCompleted: {
        var file = Sys.getenv("TICKETS_DB") || ":memory:";
        _db = new _sql.QSqlDatabase("QSQLITE");
        _db.setDatabaseName(file);
        if (!_db.open()) throw new Error("cannot open " + file + ": " + _db.lastError().text);
        // A write waits for the disk, and every tab waits with it. In this mode it is a
        // short wait: a power cut may cost the last writes, never the file.
        _run("PRAGMA journal_mode = WAL");
        _run("PRAGMA synchronous = NORMAL");
        // The version of the tables is in the file. A later one adds its step here.
        if (_run("PRAGMA user_version")[0].user_version < 1) {
            _run("CREATE TABLE ticket (id INTEGER PRIMARY KEY, title TEXT NOT NULL, text TEXT NOT NULL, author TEXT NOT NULL,"
                 + " state TEXT NOT NULL DEFAULT 'open', created INTEGER NOT NULL, version INTEGER NOT NULL DEFAULT 1)");
            _run("CREATE TABLE comment (id INTEGER PRIMARY KEY, ticket INTEGER NOT NULL REFERENCES ticket(id),"
                 + " text TEXT NOT NULL, author TEXT NOT NULL, created INTEGER NOT NULL)");
            _run("CREATE INDEX comment_ticket ON comment(ticket)");
            _run("PRAGMA user_version = 1");
            if (file === ":memory:") _samples();
        }
        _count();
    }

    // --- reading ---------------------------------------------------------------------
    function find(search, state) {      // state: "open", "closed" or "all"
        return _run("SELECT id, title, author, state, created,"
                    + " (SELECT count(*) FROM comment WHERE ticket = ticket.id) AS comments FROM ticket"
                    + " WHERE (? = 'all' OR state = ?) AND instr(lower(title), lower(?)) > 0"
                    + " ORDER BY id DESC LIMIT 100", [state, state, search]);
    }
    function get(id) {                  // null: there is no such ticket
        var ticket = _run("SELECT * FROM ticket WHERE id = ?", [id])[0];
        if (!ticket) return null;
        ticket.comments = _run("SELECT id, text, author, created FROM comment WHERE ticket = ? ORDER BY id", [id]);
        return ticket;
    }

    // --- writing: a promise of the caller, rejected with a message for the user ---------
    function create(user, title, text) {
        _run("INSERT INTO ticket (title, text, author, created) VALUES (?, ?, ?, ?)",
             [_title(title), _text(text), _known(user), Date.now()]);
        return _done(_run("SELECT last_insert_rowid() AS id")[0].id);
    }
    // `version` is the one the user began with: whoever saves second does not undo the
    // work of the first without knowing.
    function edit(user, id, version, title, text) {
        var ticket = _existing(id);
        if (ticket.author !== _known(user)) throw new Error("Only " + ticket.author + " can change this ticket.");
        if (ticket.version !== version) throw new Error("This ticket was changed while you were writing.");
        _run("UPDATE ticket SET title = ?, text = ?, version = version + 1 WHERE id = ?", [_title(title), _text(text), id]);
        return _done(id);
    }
    function setOpen(user, id, open) {
        _known(user);
        _existing(id);
        _run("UPDATE ticket SET state = ? WHERE id = ?", [open ? "open" : "closed", id]);
        return _done(id);
    }
    function comment(user, id, text) {
        _existing(id);
        if (!_text(text)) throw new Error("There is nothing in this comment.");
        _run("INSERT INTO comment (ticket, text, author, created) VALUES (?, ?, ?, ?)", [id, _text(text), _known(user), Date.now()]);
        return _done(id);
    }

    // --- inside ------------------------------------------------------------------------
    function _known(user) {
        if (!user) throw new Error("Log in first.");
        return user;
    }
    function _existing(id) {
        var ticket = _run("SELECT * FROM ticket WHERE id = ?", [id])[0];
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
    function _count() { openCount = _run("SELECT count(*) AS n FROM ticket WHERE state = 'open'")[0].n }
    function _done(id) {
        _count();
        changed(id);
        return id;
    }
    // Values go in by `?`, never as a part of the text.
    function _run(sql, values) {
        var q = new _sql.QSqlQuery(_db), rows = [];
        q.prepare(sql);
        (values || []).forEach(v => q.addBindValue(v));
        if (!q.exec()) throw new Error("database: " + q.lastError().text);
        while (q.next()) rows.push(q.record());
        return rows;
    }
    function _samples() {
        var door = create("ada", "The front door does not close", "Since the storm. It has to be pulled hard.");
        create("ben", "Coffee machine: “error 7”", "It says that and stops.\nSwitching it off and on helps for a day.");
        setOpen("ben", create("ada", "New light for the stairs", ""), false);
        comment("ben", door, "I will have a look on Monday.");
    }
}
