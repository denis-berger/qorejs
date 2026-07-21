#!/usr/bin/env qorejs
// requires: sql
//
// tests/test-cli-sql.js — cli.sql backend (lib/cli.js sequencing step 3a).
// Wires a SQLite table behind cli.resource + cli.sql and exercises print/find/
// add/set/remove + selectors + export through the SAME model/grammar path the
// Array backend uses — proving the backend seam is interchangeable. Avoids BOOL
// fields (documented v1 limit: SQLite stores 0/1, framework-side filter
// mismatches 'true'); uses name/type/age which round-trip cleanly.
var t = require("../lib/test");
var cli = require("../lib/cli");
var { QSqlDatabase, QSqlQuery } = require('qore:sql');

function openDb() {
    var db = new QSqlDatabase("QSQLITE");
    db.setDatabaseName(":memory:");
    db.open();
    return db;
}

function makeTree(db) {
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE interface (id INTEGER PRIMARY KEY, name TEXT, type TEXT, age INT)");
    q.exec("INSERT INTO interface (name, type, age) VALUES ('eth0','ethernet',1)");
    q.exec("INSERT INTO interface (name, type, age) VALUES ('wlan0','wireless',2)");
    return cli.tree({
        interface: cli.resource({
            nameField: 'name',
            schema: { name: 'string', type: ['ethernet', 'wireless'], age: 'int' },
            backend: cli.sql(db, 'interface')
        })
    });
}

var db = openDb();
var tree = makeTree(db);

// ---- print / find (read path) ---------------------------------------------

t.run("sql print lists rows", function () {
    var env = tree.exec('/interface', 'print');
    t.equal(env.ok, true, 'print ok');
    t.equal(env.items.length, 2, 'two rows');
    t.equal(env.items[0].name, 'eth0', 'first row name');
    t.equal(env.items[0].id, 1, 'row decorated with pk id');
});

t.run("sql find filters framework-side", function () {
    var env = tree.exec('/interface', 'find', { where: { type: 'wireless' } });
    t.equal(env.items.length, 1, 'one wireless');
    t.equal(env.items[0].name, 'wlan0', 'wlan0 found');
});

t.run("sql print where matches int coercion", function () {
    var env = tree.exec('/interface', 'print', { where: { age: '2' } });
    t.equal(env.items.length, 1, 'age=2 coerced and matched');
    t.equal(env.items[0].name, 'wlan0', 'wlan0 has age 2');
});

// ---- add / set / remove (write path) --------------------------------------

t.run("sql add inserts + returns row", function () {
    var env = tree.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet', age: 3 } });
    t.equal(env.ok, true, 'add ok');
    t.equal(env.items.length, 1, 'one item echoed');
    t.equal(env.items[0].name, 'eth1', 'echoed name');
    t.ok(env.items[0].id >= 3, 'assigned pk id');
    // persisted:
    var got = tree.exec('/interface', 'find', { where: { name: 'eth1' } });
    t.equal(got.items.length, 1, 'add persisted to the table');
});

t.run("sql set by name updates row", function () {
    var env = tree.exec('/interface', 'set', { selector: 'wlan0', params: { age: 9 } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items[0].name, 'wlan0', 'updated wlan0');
    t.equal(env.items[0].age, 9, 'age updated to 9');
});

t.run("sql set by print index updates row", function () {
    tree.exec('/interface', 'print');                    // establish lastPrintOrder
    var env = tree.exec('/interface', 'set', { selector: '0', params: { age: 5 } });
    t.equal(env.ok, true, 'set by index ok');
    t.equal(env.items[0].name, 'eth0', 'index 0 is eth0');
    t.equal(env.items[0].age, 5, 'eth0 age updated to 5');
});

t.run("sql set by index via dispatch session", function () {
    var d = makeTree(openDb());                          // isolated tree + session
    d.dispatch('/interface');                            // cd into the resource
    d.dispatch('print');                                 // prints eth0, wlan0
    d.dispatch('set 0 age=7');
    var again = d.dispatch('print');
    t.match(again, /eth0.*7/, 'eth0 age 7 now visible in table');
});

t.run("sql remove by name deletes row", function () {
    var d = makeTree(openDb());
    var env = d.exec('/interface', 'remove', { selector: 'eth0' });
    t.equal(env.ok, true, 'remove ok');
    t.equal(env.items[0].name, 'eth0', 'removed eth0 echoed');
    var left = d.exec('/interface', 'print');
    t.equal(left.items.length, 1, 'one row left');
    t.equal(left.items[0].name, 'wlan0', 'only wlan0 remains');
});

// ---- envelope / error path ------------------------------------------------

t.run("sql unknown field -> error envelope (no throw)", function () {
    var env = tree.exec('/interface', 'add', { params: { bogon: 'x' } });
    t.equal(env.ok, false, 'bad add rejected');
    t.ok(env.errors.length, 'errors present');
});

t.run("sql dispatch renders failure on bad table", function () {
    // A backend pointed at a missing table throws inside exec; runVerb catches
    // and dispatch renders it as 'failure — ...' (design #13: never throws).
    var badDb = openDb();
    var d = cli.tree({
        nope: cli.resource({
            schema: { name: 'string' },
            backend: cli.sql(badDb, 'missing_table')
        })
    });
    var out = d.dispatch('/nope print');
    t.match(out, /failure/, 'missing table renders as failure, not a throw');
});

// ---- export (read path over SQL rows) -------------------------------------

t.run("sql export emits add lines", function () {
    var env = tree.exec('/interface', 'export');
    t.equal(env.ok, true, 'export ok');
    t.match(env.text, /\/interface add/, 'emits a path add line');
    t.match(env.text, /name=eth0/, 'emits a schema field, not the pk id');
    t.ok(!/id=/.test(env.text), 'pk id not leaked (id not in schema)');
});

t.summary();
