#!/usr/bin/env bash
# Qore.Sql: who owns a connection, what a dropped query holds, what can be bound
# (plans/030-global-review.md, R8-4 to R8-6 and R8-20).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
[ -d "$(dirname "$BIN")/qml/Qore/Sql" ] || { echo "SKIP: no Qore.Sql plugin"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0

part() {    # part <name> <expected output>; the script comes on stdin
    { cat <<'JS'
var { QSqlDatabase, QSqlQuery } = require("qore:sql");
function tried(fn) { try { return fn(); } catch (e) { return e.name; } }
function open(path, name) {
    var db = name ? new QSqlDatabase("QSQLITE", name) : new QSqlDatabase("QSQLITE");
    db.setDatabaseName(path);
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=100");
    db.open();
    return db;
}
function one(db, sql) { var q = new QSqlQuery(db); return q.exec(sql) && q.next() ? q.value(0) : q.lastError().text; }
JS
      cat; } >"$tmp/$1.js"
    ( timeout 20 "$BIN" "$tmp/$1.js" "$tmp" >"$tmp/$1.out" 2>"$tmp/$1.err" </dev/null; rc=$?
      { [ $rc = 0 ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
          || { echo "FAIL: $1: exit code $rc"; diff <(echo "$2") "$tmp/$1.out"; head -4 "$tmp/$1.err"; } >"$tmp/$1.fail" ) 2>/dev/null &
}

# ---- a second database under the same name takes the connection over (R8-4) ----------
part same-name 'false true
true 1
false 1' <<'JS'
var first = open(":memory:", "same"), second = open(":memory:", "same");
console.log(first.isOpen(), second.isOpen());
first = null;
gc();
setTimeout(function () {
    gc();
    console.log(second.isOpen(), one(second, "select 1"));
    var third = open(":memory:", "same");
    second.close();
    console.log(second.isOpen(), one(third, "select 1"));
    exit(0);
}, 20);
JS

# ---- a dropped query lets go (R8-5) ---------------------------------------------------
part unfinished 'true' <<'JS'
var a = open(argv[1] + "/lock"), b = open(argv[1] + "/lock");
one(a, "create table t (v)"); one(a, "insert into t values (1), (2)");
(function () { var q = new QSqlQuery(a); q.exec("select v from t"); q.next(); })();
gc();
setTimeout(function () {
    gc();
    var q = new QSqlQuery(b);
    console.log(q.exec("drop table t") || q.lastError().text);
    exit(0);
}, 20);
JS
part query-outlives '1 2
closed' <<'JS'
var q = (function () { var q = new QSqlQuery(open(":memory:")); q.exec("select 1 union select 2"); return q; })();
gc();
setTimeout(function () {
    gc();
    q.next(); var first = q.value(0); q.next();
    console.log(first, q.value(0));
    var db = open(":memory:"), left = new QSqlQuery(db);
    left.exec("select 1");
    db.close();
    console.log(left.exec("select 1") ? "open" : "closed");
    exit(0);
}, 20);
JS

# ---- what can be bound (R8-6, R8-20) --------------------------------------------------
part values 'null null integer integer integer real text blob:0102 blob:02 blob:' <<'JS'
var db = open(":memory:"), q = new QSqlQuery(db);
q.prepare("select typeof(:v), hex(:v)");
var u8 = new Uint8Array([1, 2]);
console.log([null, undefined, true, 5, 3000000000, 1.5, "x", u8, u8.subarray(1), new ArrayBuffer(0)].map(function (v) {
    q.bindValue(":v", v);
    q.exec(); q.next();
    return q.value(0) + (q.value(0) === "blob" ? ":" + q.value(1) : "");
}).join(" "));
exit(0);
JS
part refused 'TypeError TypeError TypeError TypeError TypeError
TypeError TypeError RangeError RangeError
kept 1 kept 2
false 1' <<'JS'
var db = open(":memory:"), q = new QSqlQuery(db);
one(db, "create table t (a, b)");
q.prepare("insert into t values (:a, ':no')");
console.log([[1], {}, function () {}, new QDate_(), [new Uint8Array(1)]].map(function (v) {
    return tried(function () { q.bindValue("a", v); return "bound"; }); }).join(" "));
console.log(tried(function () { q.bindValue(":b", 1); return "bound"; }),
            tried(function () { q.bindValue(":no", 1); return "bound"; }),
            tried(function () { q.bindValue(-1, 1); return "bound"; }),
            tried(function () { q.bindValue(1e9, 1); return "bound"; }));
q.bindValue("a", "kept 1"); q.exec();
q.bindValue(":a", "kept 2"); q.exec();
console.log(one(db, "select group_concat(a, ' ') from t"));
var bad = new QSqlQuery(db), prepared = bad.prepare("insert into nothing values (:a)");
bad.bindValue(":a", 1);                         // exec() tells
bad.exec();
console.log(prepared, bad.lastError().isValid ? 1 : 0);
function QDate_() { return new QFile("x"); }
exit(0);
JS
part batch 'true 3
TypeError TypeError TypeError TypeError 3' <<'JS'
var db = open(":memory:"), q = new QSqlQuery(db);
one(db, "create table t (a, b)");
q.prepare("insert into t values (?, ?)");
q.addBindValue([1, 2, 3]); q.addBindValue(["a", null, new Uint8Array([1])]);
console.log(q.execBatch(), one(db, "select count(*) from t"));
function batch(a, b, run) {
    return tried(function () { q.prepare("insert into t values (?, ?)"); q.addBindValue(a); q.addBindValue(b); return q[run](); });
}
console.log(batch([1, 2, 3], [1], "execBatch"), batch([1, 2], 5, "execBatch"), batch([1], [2], "exec"),
            batch([1, {}], [1, 2], "execBatch"), one(db, "select count(*) from t"));
exit(0);
JS

wait
for f in "$tmp"/*.fail; do [ -s "$f" ] && { cat "$f"; fail=1; }; done
[ "$fail" = 0 ] && echo "PASS: test-sql-binding"
exit "$fail"
