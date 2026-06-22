#!/usr/bin/env qorejs
// requires: sql
var { QSqlDatabase } = require('qore:sql');
var t = require("../lib/test");

t.run("drivers() returns a real Array containing QSQLITE", function () {
    var d = QSqlDatabase.drivers();
    t.ok(Array.isArray(d), "drivers() returns a real JS Array");
    t.ok(d.indexOf("QSQLITE") >= 0, "QSQLITE present");
});

t.run("isDriverAvailable", function () {
    t.equal(QSqlDatabase.isDriverAvailable("QSQLITE"), true, "sqlite available");
    t.equal(QSqlDatabase.isDriverAvailable("NOTAREALDRIVER"), false, "bogus driver unavailable");
});

t.run("new QSqlDatabase(QSQLITE) — isValid before open, open(), close()", function () {
    var db = new QSqlDatabase("QSQLITE");
    t.ok(db.isValid(), "isValid before open");
    t.ok(!db.isOpen(), "not open yet");
    db.setDatabaseName(":memory:");
    t.equal(db.open(), true, "open succeeds");
    t.equal(db.isOpen(), true, "isOpen true after open");
    t.equal(db.driverName(), "QSQLITE", "driverName matches");
    var err = db.lastError();
    t.equal(err.isValid, false, "no error after successful open");
    db.close();
    t.equal(db.isOpen(), false, "closed");
});

t.run("addDatabase shim works equivalently", function () {
    var db = QSqlDatabase.addDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    t.equal(db.open(), true, "addDatabase-constructed db opens");
    db.close();
});

t.run("distinct auto-generated connection names", function () {
    var a = new QSqlDatabase("QSQLITE");
    var b = new QSqlDatabase("QSQLITE");
    t.notEqual(a.connectionName(), b.connectionName(), "names differ");
    a.close(); b.close();
});

t.run("explicit connection name preserved", function () {
    var db = new QSqlDatabase("QSQLITE", "my_named_conn");
    t.equal(db.connectionName(), "my_named_conn", "name matches");
    db.close();
});

t.run("open() failure surfaces in lastError()", function () {
    var db = new QSqlDatabase("QSQLITE");
    // Path under a nonexistent directory — SQLite will refuse to create.
    db.setDatabaseName("/nonexistent/dir/does/not/exist.db");
    var ok = db.open();
    t.equal(ok, false, "open returns false");
    t.equal(db.lastError().isValid, true, "lastError is valid");
    t.ok(typeof db.lastError().text === "string" && db.lastError().text.length > 0,
         "error text present");
    db.close();
});

t.run("transaction/commit/rollback return booleans", function () {
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    db.open();
    t.equal(typeof db.transaction(), "boolean", "transaction");
    t.equal(typeof db.commit(),      "boolean", "commit");
    t.equal(typeof db.rollback(),    "boolean", "rollback");
    db.close();
});

t.summary();
