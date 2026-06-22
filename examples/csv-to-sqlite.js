#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Stream a CSV file into a SQLite table using QFile + QTextStream + QSqlQuery.
// Usage: qorejs csv-to-sqlite.js input.csv output.db [tableName]
//
// The CSV's first row is treated as the column header. Commas inside quotes
// are NOT supported — keep the example small; real CSV parsing belongs in a
// library.

if (argv.length < 3) {
    console.error("usage: csv-to-sqlite.js <input.csv> <output.db> [tableName]");
    exit(2);
}
var csvPath = argv[1];
var dbPath  = argv[2];
var tableName = argv[3] || "data";

function splitCsv(line) {
    return line.split(",").map(function (s) { return s.trim(); });
}

var f = new QFile(csvPath);
if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) {
    console.error("cannot open", csvPath, ":", f.errorString());
    exit(1);
}
var ts = new QTextStream(f);

var header = splitCsv(ts.readLine());
if (header.length === 0 || header[0] === "") {
    console.error("empty header row");
    exit(1);
}

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) {
    console.error("db open failed:", db.lastError().text);
    exit(1);
}

var q = new QSqlQuery(db);
q.exec("DROP TABLE IF EXISTS " + tableName);
var cols = header.map(function (c) { return '"' + c + '" TEXT'; }).join(", ");
q.exec("CREATE TABLE " + tableName + " (" + cols + ")");

var placeholders = header.map(function () { return "?"; }).join(", ");
var insertSql = "INSERT INTO " + tableName + " VALUES (" + placeholders + ")";

db.transaction();
q.prepare(insertSql);
var rows = 0;
while (!ts.atEnd()) {
    var line = ts.readLine();
    if (line === "") continue;
    var parts = splitCsv(line);
    for (var i = 0; i < header.length; i++) {
        q.bindValue(i, i < parts.length ? parts[i] : null);
    }
    if (!q.exec()) {
        console.error("insert failed at row", rows + 1, ":", q.lastError().text);
        db.rollback();
        exit(1);
    }
    rows++;
}
db.commit();
f.close();

console.log("imported", rows, "rows into", tableName);
db.close();
