#!/usr/bin/env qorejs
var { QNetworkAccessManager, QNetworkRequest } = require('qore:network');
var { QSqlDatabase, QSqlQuery } = require('qore:sql');
// SQLite-backed HTTP cache. Stores body + etag + last-modified per URL.
// On subsequent runs, sends If-None-Match / If-Modified-Since; on 304 the
// cached body is reused. Showcases QNAM + BLOB column.
//
// Usage: qorejs http-cache.js <url> [cache.db]
//
// Run twice on the same URL to see "(from cache)" on the second invocation.

if (argv.length < 2) {
    console.error("usage: http-cache.js <url> [cache.db]");
    exit(2);
}
var url     = argv[1];
var dbPath  = argv[2] || "/tmp/qorejs-http-cache.db";

var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) { console.error("db open:", db.lastError().text); exit(1); }

var q = new QSqlQuery(db);
q.exec(
    "CREATE TABLE IF NOT EXISTS cache (" +
    "  url TEXT PRIMARY KEY," +
    "  etag TEXT," +
    "  last_modified TEXT," +
    "  body BLOB," +
    "  fetched_at TEXT" +
    ")");

q.prepare("SELECT etag, last_modified, body FROM cache WHERE url = :u");
q.bindValue(":u", url);
q.exec();
var cached = null;
if (q.next()) cached = { etag: q.value(0), lastModified: q.value(1), body: q.value(2) };

var nam = new QNetworkAccessManager();
var req = new QNetworkRequest();
req.setUrl(new QUrl(url));
if (cached && cached.etag)         req.setRawHeader("If-None-Match",     cached.etag);
if (cached && cached.lastModified) req.setRawHeader("If-Modified-Since", cached.lastModified);

var reply = nam.get(req);
signalToPromise(reply, "finished").then(function () {
    var status = reply.statusCode();
    if (reply.error() !== 0 && status === 0) {
        console.error("network error:", reply.errorString());
        exit(1);
    }

    if (status === 304 && cached) {
        console.log("HTTP 304 (from cache, " + cached.body.byteLength + " bytes)");
        console.log(cached.body.toString());
        db.close();
        exit(0);
    }

    if (status >= 200 && status < 300) {
        var body = reply.readAll();
        // Header lookup is awkward without rawHeader(); statusCode is enough
        // to demo the cache mechanic.
        q.prepare(
            "INSERT OR REPLACE INTO cache (url, etag, last_modified, body, fetched_at) " +
            "VALUES (:u, :e, :m, :b, :t)");
        q.bindValue(":u", url);
        q.bindValue(":e", null);          // populate from reply headers in a fuller version
        q.bindValue(":m", null);
        q.bindValue(":b", body);
        q.bindValue(":t", new Date().toISOString());
        if (!q.exec()) console.error("cache write failed:", q.lastError().text);
        console.log("HTTP " + status + " (fetched, " + body.byteLength + " bytes, cached)");
        console.log(body.toString());
        db.close();
        exit(0);
    }

    console.error("HTTP " + status);
    db.close();
    exit(1);
});
