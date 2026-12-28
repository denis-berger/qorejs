#!/usr/bin/env qorejs
// requires: sql
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Additional QSqlQuery / QSqlDatabase coverage beyond test-qsqlquery.js:
// constraint violations, multiple connections, PRAGMA round-trip, ALTER TABLE,
// executedQuery(), q.size() == -1 for SQLite SELECT, post-close failure,
// positional bindValue(int, val).
var t = require("../lib/test");

function openDb() {
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    db.open();
    return db;
}

t.run("UNIQUE constraint violation: exec false, lastError populated", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT UNIQUE)");
    t.equal(q.exec("INSERT INTO t (name) VALUES ('a')"), true, "first insert");
    var ok = q.exec("INSERT INTO t (name) VALUES ('a')");
    t.equal(ok, false, "duplicate exec returns false");
    var err = q.lastError();
    t.equal(err.isValid, true, "error valid");
    t.ok(err.nativeCode && String(err.nativeCode).length > 0, "nativeCode present");
    t.ok(err.text.toLowerCase().indexOf("unique") !== -1, "text mentions unique");
    db.close();
});

t.run("NOT NULL constraint violation", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
    q.prepare("INSERT INTO t (name) VALUES (:n)");
    q.bindValue(":n", null);
    t.equal(q.exec(), false, "null into NOT NULL fails");
    t.equal(q.lastError().isValid, true, "error valid");
    db.close();
});

t.run("two simultaneous connections are isolated", function () {
    var pathA = "/tmp/qorejs-sql-iso-a-" + Date.now() + ".db";
    var pathB = "/tmp/qorejs-sql-iso-b-" + Date.now() + ".db";

    var a = new QSqlDatabase("QSQLITE", "iso_a_" + Date.now());
    a.setDatabaseName(pathA);
    t.equal(a.open(), true, "a opens");
    var b = new QSqlDatabase("QSQLITE", "iso_b_" + Date.now());
    b.setDatabaseName(pathB);
    t.equal(b.open(), true, "b opens");
    t.notEqual(a.connectionName(), b.connectionName(), "distinct connection names");

    var qa = new QSqlQuery(a);
    var qb = new QSqlQuery(b);
    qa.exec("CREATE TABLE t (v TEXT)");
    qb.exec("CREATE TABLE t (v TEXT)");
    qa.exec("INSERT INTO t VALUES ('from-a')");
    qb.exec("INSERT INTO t VALUES ('from-b')");

    qa.exec("SELECT v FROM t");
    qa.next();
    t.equal(qa.value(0), "from-a", "a sees only its row");

    qb.exec("SELECT v FROM t");
    qb.next();
    t.equal(qb.value(0), "from-b", "b sees only its row");

    a.close();
    b.close();
    var fa = new QFile(pathA); if (fa.exists()) fa.remove();
    var fb = new QFile(pathB); if (fb.exists()) fb.remove();
});

t.run("PRAGMA round-trip: journal_mode", function () {
    // In-memory DBs reject WAL, so use a file path.
    var path = "/tmp/qorejs-sql-wal-" + Date.now() + ".db";
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(path);
    db.open();

    var q = new QSqlQuery(db);
    t.equal(q.exec("PRAGMA journal_mode = WAL"), true, "set wal");
    q.next();
    t.equal(String(q.value(0)).toLowerCase(), "wal", "journal_mode is wal");

    q.exec("PRAGMA journal_mode");
    q.next();
    t.equal(String(q.value(0)).toLowerCase(), "wal", "still wal on re-read");
    db.close();

    var f = new QFile(path);   if (f.exists())   f.remove();
    var w = new QFile(path + "-wal"); if (w.exists()) w.remove();
    var s = new QFile(path + "-shm"); if (s.exists()) s.remove();
});

t.run("ALTER TABLE ADD COLUMN, then read back", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    q.exec("INSERT INTO t (name) VALUES ('alice')");
    t.equal(q.exec("ALTER TABLE t ADD COLUMN age INTEGER DEFAULT 0"), true, "alter");
    q.exec("UPDATE t SET age = 30 WHERE name = 'alice'");
    q.exec("SELECT name, age FROM t");
    q.next();
    t.equal(q.value("name"), "alice", "name preserved");
    t.equal(q.value("age"), 30, "new column populated");
    db.close();
});

t.run("executedQuery() returns the SQL last exec'd", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (v INTEGER)");
    q.exec("SELECT * FROM t");
    t.match(q.executedQuery(), /select/i, "executedQuery() reports SELECT");
});

t.run("q.size() === -1 for SQLite SELECT (driver doesn't report)", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (v INTEGER)");
    for (var i = 0; i < 3; i++) q.exec("INSERT INTO t VALUES (" + i + ")");
    q.exec("SELECT v FROM t");
    t.equal(q.size(), -1, "size is -1 for SQLite SELECT");
    db.close();
});

t.run("bindValue with positional integer index", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (a TEXT, b INTEGER)");
    q.prepare("INSERT INTO t VALUES (?, ?)");
    q.bindValue(0, "x");
    q.bindValue(1, 99);
    t.equal(q.exec(), true, "positional bindValue exec");
    q.exec("SELECT a, b FROM t");
    q.next();
    t.equal(q.value(0), "x", "a");
    t.equal(q.value(1), 99, "b");
    db.close();
});

t.run("query after db.close(): fails gracefully, no crash", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (v INTEGER)");
    db.close();
    // The query's underlying connection is gone. exec must return false,
    // not crash.
    var ok = q.exec("INSERT INTO t VALUES (1)");
    t.equal(ok, false, "exec after close returns false");
    // lastError() is still readable.
    var err = q.lastError();
    t.ok(typeof err.text === "string", "lastError text readable");
});

// Qt binds a "null" string as NULL, and JSON.parse() makes such a "".
t.run("empty text and empty bytes are not NULL", function () {
    var db = openDb(), q = new QSqlQuery(db);
    function typeOf(value) {
        q.prepare("SELECT typeof(?)");
        q.addBindValue(value);
        q.exec();
        q.next();
        return q.value(0);
    }
    t.equal(typeOf(JSON.parse('{ "a": "" }').a), "text", "from JSON.parse");
    t.equal(typeOf(""), "text", "a literal");
    t.equal(typeOf(new ArrayBuffer(0)), "blob", "bytes");
    t.equal(typeOf(null), "null", "null is NULL");
    q.prepare("SELECT typeof(:v)");
    q.bindValue(":v", JSON.parse('""'));
    q.exec();
    q.next();
    t.equal(q.value(0), "text", "by name");
    db.close();
});

t.summary();
