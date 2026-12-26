#!/usr/bin/env qorejs
// requires: sql
// The settings of a QSqlDatabase and where a QSqlQuery stands
// (plans/030-global-review.md, R14-21).
var S = require("qore:sql"), t = require("../lib/test.js"), db = new S.QSqlDatabase("QSQLITE", "members");

t.run("QSqlDatabase settings", function () {
    [["HostName", "h"], ["Port", 12], ["UserName", "u"], ["ConnectOptions", "QSQLITE_BUSY_TIMEOUT=100"],
     ["DatabaseName", ":memory:"]].forEach(function (s) {
        db["set" + s[0]](s[1]);
        t.equal(db[s[0][0].toLowerCase() + s[0].slice(1)](), s[1]);
    });
    db.setPassword("p");
    t.deepEqual([db.connectionName(), db.driverName(), db.isValid(), db.isOpen()], ["members", "QSQLITE", true, false]);
    t.ok(db.open() && db.isOpen(), db.lastError().text);
});
t.run("QSqlQuery position", function () {
    var q = new S.QSqlQuery(db);
    t.ok(!q.isActive() && !q.isValid());
    t.ok(q.exec("CREATE TABLE a(x)") && q.exec("INSERT INTO a VALUES (1), (2), (3)"));
    t.ok(!q.isSelect() && q.isActive());
    t.equal(q.numRowsAffected(), 3);
    t.ok(q.exec("SELECT x FROM a ORDER BY x") && q.isSelect() && !q.isValid());
    var seen = [];
    [q.next, q.last, q.previous, q.first, function () { return q.seek(2); }].forEach(function (move) {
        seen.push(move.call(q) && q.isValid() && q.at() + ":" + q.value(0));
    });
    t.deepEqual(seen, ["0:1", "2:3", "1:2", "0:1", "2:3"]);
    t.ok(!q.next() && !q.isValid());
    q.finish();
    t.ok(!q.isActive());
    t.ok(q.exec("SELECT 1") && q.isActive());
    q.clear();
    t.ok(!q.isActive() && !q.isValid());
});
t.summary();
