#!/usr/bin/env qorejs
// requires: sql
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
var t = require("../lib/test");

function openDb() {
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    db.open();
    return db;
}

t.run("CREATE/INSERT/SELECT round-trip", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    t.equal(q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, val TEXT)"), true, "create");
    t.equal(q.exec("INSERT INTO t (val) VALUES ('hi')"), true, "insert");
    t.equal(q.numRowsAffected(), 1, "rowsAffected");
    t.equal(q.lastInsertId(), 1, "lastInsertId");

    q.exec("SELECT id, val FROM t");
    t.ok(q.isSelect(), "isSelect after SELECT");
    t.equal(q.next(), true, "next");
    t.equal(q.value(0), 1, "value(0)");
    t.equal(q.value("val"), "hi", "value(name)");
    t.equal(q.next(), false, "no more rows");
    db.close();
});

t.run("prepare + bindValue named/positional", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, val TEXT)");

    t.equal(q.prepare("INSERT INTO t (val) VALUES (:v)"), true, "prepare named");
    q.bindValue(":v", "alpha");
    t.equal(q.exec(), true, "exec named");

    t.equal(q.prepare("INSERT INTO t (val) VALUES (?)"), true, "prepare positional");
    q.bindValue(0, "beta");
    t.equal(q.exec(), true, "exec positional");

    q.exec("SELECT val FROM t ORDER BY id");
    var got = [];
    while (q.next()) got.push(q.value(0));
    t.deepEqual(got, ["alpha", "beta"], "values match");
    db.close();
});

t.run("scalar types round-trip: int, real, text, null", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (a INTEGER, b REAL, c TEXT, d INTEGER)");
    q.prepare("INSERT INTO t VALUES (:a, :b, :c, :d)");
    q.bindValue(":a", 42);
    q.bindValue(":b", 3.14);
    q.bindValue(":c", "text");
    q.bindValue(":d", null);
    t.equal(q.exec(), true, "insert mixed");

    q.exec("SELECT a, b, c, d FROM t");
    q.next();
    t.equal(q.value(0), 42, "int");
    t.equal(q.value(1), 3.14, "real");
    t.equal(q.value(2), "text", "text");
    t.equal(q.value(3), null, "null");
    db.close();
});

t.run("execBatch with addBindValue array", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (val TEXT)");
    q.prepare("INSERT INTO t (val) VALUES (?)");
    q.addBindValue(["a", "b", "c"]);
    t.equal(q.execBatch(), true, "execBatch");

    q.exec("SELECT val FROM t ORDER BY rowid");
    var got = [];
    while (q.next()) got.push(q.value(0));
    t.deepEqual(got, ["a", "b", "c"], "three rows inserted");
    db.close();
});

t.run("BLOB round-trip via ArrayBuffer", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (data BLOB)");

    var payload = [0x00, 0x01, 0x02, 0xFF, 0xFE, 0x7F, 0x80];
    var arr = new Uint8Array(payload);
    q.prepare("INSERT INTO t (data) VALUES (:d)");
    q.bindValue(":d", arr.buffer);
    t.equal(q.exec(), true, "blob insert");

    q.exec("SELECT data FROM t");
    q.next();
    var back = q.value(0);
    t.equal(back.constructor.name, "ArrayBuffer", "blob returned as ArrayBuffer");
    var backArr = new Uint8Array(back);
    t.equal(backArr.length, payload.length, "byte length");
    var match = true;
    for (var i = 0; i < payload.length; i++)
        if (backArr[i] !== payload[i]) { match = false; break; }
    t.ok(match, "bytes preserved (including 0x00 and 0xFF)");
    db.close();
});

t.run("DATETIME column round-trip (SQLite returns as string)", function () {
    // SQLite stores DATETIME as TEXT; the QSQLITE driver returns it as a
    // string regardless of declared column type. Scripts re-hydrate with
    // `new Date(str)`. The wrapper handles QDateTime → JS Date for drivers
    // that DO return QDateTime (e.g. QPSQL, QMYSQL with timestamp columns).
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (ts DATETIME)");

    var when = new Date(Date.UTC(2025, 5, 15, 12, 30, 45));
    q.prepare("INSERT INTO t (ts) VALUES (:ts)");
    q.bindValue(":ts", when);
    t.equal(q.exec(), true, "datetime insert");

    q.exec("SELECT ts FROM t");
    q.next();
    var back = q.value(0);
    // SQLite returns string; round-trip via new Date(back).
    var parsed = new Date(back);
    t.equal(parsed.getTime(), when.getTime(), "value parses back to original instant");
    db.close();
});

t.run("record() shape", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (id INTEGER, name TEXT)");
    q.exec("INSERT INTO t VALUES (1, 'alice')");
    q.exec("SELECT id, name FROM t");
    q.next();
    var r = q.record();
    t.equal(r.id, 1, "record.id");
    t.equal(r.name, "alice", "record.name");
    db.close();
});

t.run("duplicate column names: last wins, value(i) works", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("SELECT 1 AS x, 2 AS x");
    q.next();
    var r = q.record();
    t.equal(r.x, 2, "second column overwrites in record()");
    t.equal(q.value(0), 1, "value(0) reaches first column");
    t.equal(q.value(1), 2, "value(1) reaches second column");
    db.close();
});

t.run("navigation: first/last/previous/seek", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (n INTEGER)");
    for (var i = 0; i < 5; i++) q.exec("INSERT INTO t VALUES (" + i + ")");
    q.exec("SELECT n FROM t ORDER BY n");
    t.equal(q.first(), true, "first");
    t.equal(q.value(0), 0, "first row n=0");
    t.equal(q.last(), true, "last");
    t.equal(q.value(0), 4, "last row n=4");
    t.equal(q.seek(2), true, "seek 2");
    t.equal(q.value(0), 2, "row at index 2");
    t.equal(q.previous(), true, "previous");
    t.equal(q.value(0), 1, "previous gives n=1");
    db.close();
});

t.run("bad SQL → exec() false, lastError().isValid", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    var ok = q.exec("NOT VALID SQL");
    t.equal(ok, false, "bad SQL exec returns false");
    var err = q.lastError();
    t.equal(err.isValid, true, "error is valid");
    t.ok(typeof err.text === "string" && err.text.length > 0, "error text");
    db.close();
});

t.run("finish() + re-prepare same query", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (val TEXT)");
    q.prepare("INSERT INTO t (val) VALUES (:v)");
    q.bindValue(":v", "a");
    q.exec();
    q.finish();
    q.bindValue(":v", "b");
    q.exec();

    q.exec("SELECT val FROM t ORDER BY rowid");
    var got = [];
    while (q.next()) got.push(q.value(0));
    t.deepEqual(got, ["a", "b"], "both rows inserted");
    db.close();
});

t.run("value() on invalid row returns undefined", function () {
    var db = openDb();
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE t (v INTEGER)");
    q.exec("SELECT v FROM t");
    // No next() called and table empty — not on a valid row.
    t.equal(q.value(0), undefined, "value on invalid is undefined");
    db.close();
});

t.summary();
