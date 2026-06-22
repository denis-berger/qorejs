var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Worker for test-sql-worker.js. Opens its own SQLite connection and
// reports inserted rowid back to the main thread.
var db = null;

onmessage = function (args) {
    var msg = args[0];
    if (msg.cmd === "open") {
        db = new QSqlDatabase("QSQLITE", "worker_conn_" + msg.id);
        db.setDatabaseName(":memory:");
        if (!db.open()) {
            postMessage({ ok: false, err: db.lastError().text });
            return;
        }
        var q = new QSqlQuery(db);
        q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, val INTEGER)");
        postMessage({ ok: true, what: "opened", conn: db.connectionName() });
    } else if (msg.cmd === "insert") {
        var q = new QSqlQuery(db);
        q.prepare("INSERT INTO t (val) VALUES (:v)");
        q.bindValue(":v", msg.value);
        q.exec();
        postMessage({ ok: true, what: "inserted", rowid: q.lastInsertId() });
    } else if (msg.cmd === "count") {
        var q = new QSqlQuery(db);
        q.exec("SELECT COUNT(*) FROM t");
        q.next();
        postMessage({ ok: true, what: "count", count: q.value(0) });
    } else if (msg.cmd === "bye") {
        db.close();
        postMessage({ ok: true, what: "closed" });
    }
};
