#!/usr/bin/env qorejs
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// Walk /proc/<pid>/status, insert one row per process into SQLite, then run
// a few sample queries. Pairs QDir + QFile with the SQL module.
//
// Usage: qorejs proc-snapshot.js [output.db]

var dbPath = argv[1] || ":memory:";

function readStatus(pid) {
    var f = new QFile("/proc/" + pid + "/status");
    if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return null;
    var out = { pid: parseInt(pid, 10) };
    var data = f.readAll().toString().split("\n");
    f.close();
    for (var i = 0; i < data.length; i++) {
        var line = data[i];
        var sep = line.indexOf(":");
        if (sep < 0) continue;
        var k = line.substring(0, sep).trim();
        var v = line.substring(sep + 1).trim();
        if (k === "Name")    out.name = v;
        if (k === "State")   out.state = v;
        if (k === "PPid")    out.ppid = parseInt(v, 10);
        if (k === "VmRSS")   out.vm_rss_kb = parseInt(v, 10);  // "1234 kB"
        if (k === "Uid")     out.uid = parseInt(v.split(/\s+/)[0], 10);
    }
    return out;
}

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) { console.error("open:", db.lastError().text); exit(1); }

var q = new QSqlQuery(db);
q.exec("DROP TABLE IF EXISTS proc");
q.exec("CREATE TABLE proc (" +
       "pid INTEGER PRIMARY KEY, name TEXT, state TEXT, " +
       "ppid INTEGER, uid INTEGER, vm_rss_kb INTEGER)");

var d = new QDir("/proc");
var entries = d.entryList(QDir.Dirs | QDir.NoDotAndDotDot);

db.transaction();
q.prepare("INSERT INTO proc (pid, name, state, ppid, uid, vm_rss_kb) " +
          "VALUES (:pid, :name, :state, :ppid, :uid, :rss)");
var n = 0;
for (var i = 0; i < entries.length; i++) {
    if (!/^\d+$/.test(entries[i])) continue;
    var st = readStatus(entries[i]);
    if (!st || !st.name) continue;
    q.bindValue(":pid",   st.pid);
    q.bindValue(":name",  st.name);
    q.bindValue(":state", st.state || null);
    q.bindValue(":ppid",  st.ppid || null);
    q.bindValue(":uid",   st.uid || null);
    q.bindValue(":rss",   st.vm_rss_kb || null);
    if (q.exec()) n++;
}
db.commit();
console.log("snapshot:", n, "processes");

console.log("\ntop 5 by RSS:");
q.exec("SELECT pid, name, vm_rss_kb FROM proc " +
       "WHERE vm_rss_kb IS NOT NULL ORDER BY vm_rss_kb DESC LIMIT 5");
while (q.next()) {
    console.log("  pid=" + q.value(0), "rss=" + q.value(2) + "kB", q.value(1));
}

console.log("\nstate counts:");
q.exec("SELECT state, COUNT(*) FROM proc GROUP BY state ORDER BY 2 DESC");
while (q.next()) {
    console.log("  " + q.value(0) + ": " + q.value(1));
}

db.close();
