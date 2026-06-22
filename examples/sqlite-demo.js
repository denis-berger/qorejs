#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// SQLite demo: CRUD on an in-memory database.

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(":memory:");
if (!db.open()) {
    console.error("open failed:", db.lastError().text);
    exit(1);
}

var q = new QSqlQuery(db);
q.exec("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");

// Insert a few rows via a single prepared statement.
db.transaction();
q.prepare("INSERT INTO people (name, age) VALUES (:n, :a)");
[["alice", 30], ["bob", 24], ["carol", 41]].forEach(function (row) {
    q.bindValue(":n", row[0]);
    q.bindValue(":a", row[1]);
    q.exec();
});
db.commit();

console.log("after insert:");
q.exec("SELECT id, name, age FROM people ORDER BY id");
while (q.next()) console.log(" ", JSON.stringify(q.record()));

// Update one row.
q.prepare("UPDATE people SET age = age + 1 WHERE name = :n");
q.bindValue(":n", "bob");
q.exec();
console.log("bob's birthday — rows affected:", q.numRowsAffected());

// Delete one row.
q.exec("DELETE FROM people WHERE name = 'alice'");
console.log("deleted alice — rows affected:", q.numRowsAffected());

console.log("final state:");
q.exec("SELECT name, age FROM people ORDER BY name");
while (q.next()) console.log(" ", q.value("name"), "=", q.value("age"));

db.close();
