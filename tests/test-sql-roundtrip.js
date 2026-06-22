#!/usr/bin/env qorejs
// requires: sql
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// End-to-end SQLite test: transactions, prepared statements, iteration.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(":memory:");
assert(db.open(), "open in-memory db");

var q = new QSqlQuery(db);
assert(q.exec("CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT)"), "create");

assert(db.transaction(), "begin transaction");
var words = ["alpha", "beta", "gamma"];
for (var i = 0; i < words.length; i++) {
    q.prepare("INSERT INTO kv VALUES (:k, :v)");
    q.bindValue(":k", "key" + i);
    q.bindValue(":v", words[i]);
    assert(q.exec(), "insert " + i);
}
assert(db.commit(), "commit");

assert(q.exec("SELECT key, value FROM kv ORDER BY key"), "select");
var rows = [];
while (q.next()) rows.push(q.record());
assert(rows.length === 3, "row count");
assert(rows[0].key === "key0" && rows[0].value === "alpha", "row 0");
assert(rows[2].key === "key2" && rows[2].value === "gamma", "row 2");

// Rollback test
assert(db.transaction(), "tx2");
assert(q.exec("INSERT INTO kv VALUES ('x', 'y')"), "ins x");
assert(db.rollback(), "rollback");
q.exec("SELECT COUNT(*) FROM kv");
q.next();
assert(q.value(0) === 3, "rollback discarded insert (count still 3)");

db.close();
exit(0);
