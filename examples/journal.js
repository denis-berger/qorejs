#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Tiny SQLite-backed journal. Append timestamped entries; query them.
//
// Usage:
//   qorejs journal.js add "what I did today"
//   qorejs journal.js list                  # all entries
//   qorejs journal.js since 1h              # entries from the last hour
//                          1d              # ...or day
//                          7d
//   qorejs journal.js clear

var DB_PATH = "/tmp/qorejs-journal.db";

function open() {
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(DB_PATH);
    if (!db.open()) { console.error("open:", db.lastError().text); exit(1); }
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE IF NOT EXISTS journal (" +
           "id INTEGER PRIMARY KEY, ts TEXT, msg TEXT)");
    return db;
}

function parseInterval(s) {
    var m = /^(\d+)([smhd])$/.exec(s);
    if (!m) return null;
    var n = parseInt(m[1], 10);
    var mult = { s:1, m:60, h:3600, d:86400 }[m[2]];
    return n * mult * 1000;
}

if (argv.length < 2) {
    console.error("usage: journal.js {add MSG|list|since INTERVAL|clear}");
    exit(2);
}

var cmd = argv[1];
var db = open();
var q = new QSqlQuery(db);

if (cmd === "add") {
    var msg = argv.slice(2).join(" ");
    if (!msg) { console.error("add: empty message"); exit(2); }
    q.prepare("INSERT INTO journal (ts, msg) VALUES (:t, :m)");
    q.bindValue(":t", new Date().toISOString());
    q.bindValue(":m", msg);
    q.exec();
    console.log("added entry", q.lastInsertId());
} else if (cmd === "list") {
    q.exec("SELECT id, ts, msg FROM journal ORDER BY id");
    while (q.next()) {
        console.log("#" + q.value("id"), q.value("ts"), q.value("msg"));
    }
} else if (cmd === "since") {
    var iv = parseInterval(argv[2] || "");
    if (iv === null) { console.error("since: bad interval (e.g. 1h, 30m, 7d)"); exit(2); }
    var cutoff = new Date(Date.now() - iv).toISOString();
    q.prepare("SELECT id, ts, msg FROM journal WHERE ts >= :c ORDER BY id");
    q.bindValue(":c", cutoff);
    q.exec();
    while (q.next()) {
        console.log("#" + q.value("id"), q.value("ts"), q.value("msg"));
    }
} else if (cmd === "clear") {
    q.exec("DELETE FROM journal");
    console.log("cleared", q.numRowsAffected(), "entries");
} else {
    console.error("unknown command:", cmd);
    exit(2);
}

db.close();
