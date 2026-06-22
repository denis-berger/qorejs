var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Worker for sqlite-worker.js. Maintains its own SQLite connection on the
// worker thread (Qt requires per-thread DB connections).
var db = null;

onmessage = function (args) {
    var msg = args[0];
    if (msg.cmd === "open") {
        db = new QSqlDatabase("QSQLITE", "wtask_" + msg.id);
        db.setDatabaseName(msg.path);
        if (!db.open()) {
            postMessage({ id: msg.id, ok: false, err: db.lastError().text });
            return;
        }
        var q = new QSqlQuery(db);
        q.exec("CREATE TABLE IF NOT EXISTS work (" +
               "id INTEGER PRIMARY KEY, payload TEXT, result TEXT)");
        postMessage({ id: msg.id, ok: true });
    } else if (msg.cmd === "process") {
        // Pretend "work": uppercase the payload.
        var q = new QSqlQuery(db);
        q.prepare("UPDATE work SET result = :r WHERE id = :i");
        q.bindValue(":r", msg.payload.toUpperCase());
        q.bindValue(":i", msg.id);
        q.exec();
        postMessage({ id: msg.id, ok: true, rows: q.numRowsAffected() });
    } else if (msg.cmd === "bye") {
        db.close();
        postMessage({ ok: true });
    }
};
