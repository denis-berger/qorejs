#!/usr/bin/env qorejs
// requires: sql
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Worker thread owns its own QSqlDatabase connection. Verifies that
// thread_local EventTracker plumbing extends to SQL bindings (i.e. nothing
// in the SQL wrapper grabs the main thread's tracker) and that two
// independent connections live in different threads.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var w = new Worker(__dirname + "/fixtures/sql-worker.js");

var step = 0;
w.onmessage = function (args) {
    var msg = args[0];
    assert(msg.ok, "step " + step + ": " + JSON.stringify(msg));
    if (step === 0) {
        assert(msg.what === "opened", "opened");
        assert(typeof msg.conn === "string" && msg.conn.length > 0, "conn name");
        w.postMessage({ cmd: "insert", value: 10 });
    } else if (step === 1) {
        assert(msg.what === "inserted", "inserted");
        assert(msg.rowid === 1, "rowid 1");
        w.postMessage({ cmd: "insert", value: 20 });
    } else if (step === 2) {
        assert(msg.rowid === 2, "rowid 2");
        w.postMessage({ cmd: "count" });
    } else if (step === 3) {
        assert(msg.count === 2, "count is 2 in worker DB");
        w.postMessage({ cmd: "bye" });
    } else if (step === 4) {
        assert(msg.what === "closed", "closed");
        w.terminate();
        // Main thread also has its own DB to prove isolation.
        var db = new QSqlDatabase("QSQLITE", "main_conn");
        db.setDatabaseName(":memory:");
        assert(db.open(), "main db opens");
        var q = new QSqlQuery(db);
        q.exec("CREATE TABLE t (v INTEGER)");
        q.exec("SELECT COUNT(*) FROM t");
        q.next();
        assert(q.value(0) === 0, "main DB has its own empty table");
        db.close();
        exit(0);
    }
    step++;
};

w.postMessage({ cmd: "open", id: 1 });
