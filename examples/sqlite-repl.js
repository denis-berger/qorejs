#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// A small sqlite3: reads SQL, a statement per line, and prints the rows with tabs.
//
//   qorejs sqlite-repl.js [db]
//   echo 'SELECT 1' | qorejs sqlite-repl.js :memory:

var dbPath = argv[1] || ":memory:";

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) { console.error("open:", db.lastError().text); exit(1); }

var f = new QFile("/dev/stdin");
if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) {
    console.error("cannot open stdin"); exit(1);
}

function runSql(sql) {
    sql = sql.replace(/;\s*$/, "").trim();
    if (!sql) return;
    var q = new QSqlQuery(db);
    if (!q.exec(sql)) {
        console.error("ERR:", q.lastError().text);
        return;
    }
    if (q.isSelect()) {
        var rec = q.record();
        var cols = [];
        for (var k in rec) cols.push(k);
        console.log(cols.join("\t"));
        var rows = 0;
        while (q.next()) {
            var line = [];
            for (var i = 0; i < cols.length; i++) {
                var v = q.value(i);
                line.push(v === null ? "" : String(v));
            }
            console.log(line.join("\t"));
            rows++;
        }
        console.log("-- " + rows + " row(s)");
    } else {
        console.log("-- " + q.numRowsAffected() + " row(s) affected");
    }
}

while (true) {
    var line = f.readLine().toString();
    if (!line.length) break;
    runSql(line);
}

f.close();
db.close();
