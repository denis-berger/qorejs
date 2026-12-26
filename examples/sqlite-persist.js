#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Persistent SQLite: opens a real file, creates schema on first run, then
// appends one row per invocation. Run multiple times to see persistence.

var dbPath = QStandardPaths.writableLocation(QStandardPaths.TempLocation) + "/qorejs_sqlite_persist.db";

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) {
    console.error("open failed:", db.lastError().text);
    exit(1);
}

var q = new QSqlQuery(db);
q.exec("CREATE TABLE IF NOT EXISTS log (id INTEGER PRIMARY KEY, ts TEXT, msg TEXT)");

q.prepare("INSERT INTO log (ts, msg) VALUES (:ts, :msg)");
q.bindValue(":ts", new Date().toISOString());
q.bindValue(":msg", argv.length > 1 ? argv.slice(1).join(" ") : "no message");
q.exec();

console.log("rows in log table:");
q.exec("SELECT id, ts, msg FROM log ORDER BY id");
while (q.next()) {
    console.log(" ", q.value("id"), q.value("ts"), q.value("msg"));
}

db.close();
console.log("(persistent file: " + dbPath + ")");
