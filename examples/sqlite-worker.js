#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// A Worker for the rows of an SQLite table. Each thread needs a QSqlDatabase of its own: Qt does not
// let two share one.

var dbPath = "/tmp/qorejs-sqlite-worker.db";

var main = new QSqlDatabase("QSQLITE", "main_conn");
main.setDatabaseName(dbPath);
if (!main.open()) { console.error("main open:", main.lastError().text); exit(1); }

var mq = new QSqlQuery(main);
mq.exec("DROP TABLE IF EXISTS work");
mq.exec("CREATE TABLE work (id INTEGER PRIMARY KEY, payload TEXT, result TEXT)");
mq.prepare("INSERT INTO work (id, payload) VALUES (:i, :p)");
var items = ["hello", "world", "from", "qorejs"];
items.forEach(function (s, i) {
    mq.bindValue(":i", i + 1);
    mq.bindValue(":p", s);
    mq.exec();
});
console.log("enqueued", items.length, "items");

var w = new Worker(__dirname + "/sqlite-worker-task.js");
var processed = 0;
w.onmessage = function (args) {
    var msg = args[0];
    if (!msg.ok) { console.error("worker error:", msg.err); exit(1); }
    if (msg.id === 0) {
        items.forEach(function (s, i) {
            w.postMessage({ cmd: "process", id: i + 1, payload: s });
        });
    } else if (msg.id >= 1 && msg.rows !== undefined) {
        processed++;
        if (processed === items.length) {
            w.postMessage({ cmd: "bye" });
            w.terminate();
            mq.exec("SELECT id, payload, result FROM work ORDER BY id");
            while (mq.next()) {
                console.log(" ", mq.value("id"), mq.value("payload"),
                            "->", mq.value("result"));
            }
            main.close();
            var f = new QFile(dbPath); if (f.exists()) f.remove();
            exit(0);
        }
    }
};
w.postMessage({ cmd: "open", id: 0, path: dbPath });
