#!/usr/bin/env qorejs
// requires: sql
//
// tests/test-cli-sql.js — cli.sql backend (lib/cli.js sequencing step 3a).
// Wires a SQLite table behind cli.resource + cli.sql and exercises print/find/
// add/set/remove + selectors + export through the SAME model/grammar path the
// Array backend uses — proving the backend seam is interchangeable. Also BOOL
// fields (SQLite stores 0/1; bindSchema maps them back to true/false) and a
// natural-key table (opts.key names a TEXT primary key).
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

// ---- bool fields round-trip ----------------------------------------------

function makeBoolTree(db) {
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE port (id INTEGER PRIMARY KEY, name TEXT, running BOOL)");
    q.exec("INSERT INTO port (name, running) VALUES ('p1', 1)");
    q.exec("INSERT INTO port (name, running) VALUES ('p2', 0)");
    return cli.tree({
        port: cli.resource({
            schema: { name: 'string', running: 'bool' },
            backend: cli.sql(db, 'port')
        })
    });
}

t.run("sql bool column reads back as a boolean", function () {
    var b = makeBoolTree(openDb());
    var env = b.exec('/port', 'print');
    t.equal(env.items[0].running, true, '1 -> true');
    t.equal(env.items[1].running, false, '0 -> false');
});

t.run("sql bool where/find matches 'true'", function () {
    var b = makeBoolTree(openDb());
    var env = b.exec('/port', 'find', { where: { running: 'true' } });
    t.equal(env.items.length, 1, 'one running port');
    t.equal(env.items[0].name, 'p1', 'p1 is running');
});

t.run("sql bool add/set write and read back", function () {
    var b = makeBoolTree(openDb());
    var add = b.exec('/port', 'add', { params: { name: 'p3', running: 'yes' } });
    t.equal(add.ok, true, 'add ok');
    t.equal(add.items[0].running, true, 'added row echoes true');
    var set = b.exec('/port', 'set', { selector: 'p1', params: { running: 'false' } });
    t.equal(set.items[0].running, false, 'set echoes false');
    t.equal(b.exec('/port', 'find', { where: { running: 'false' } }).items.length, 2,
            'p1 + p2 now stopped');
});

t.run("sql bool export round-trips through import", function () {
    var b = makeBoolTree(openDb());
    var text = b.exec('/port', 'export').text;
    t.match(text, /name=p1 running=true/, 'export writes true, not 1');
    var c = makeBoolTree(openDb());
    c.exec('/port', 'remove', { selector: 'p1' });
    c.exec('/port', 'remove', { selector: 'p2' });
    c.replay(text);
    t.deepEqual(c.exec('/port', 'print').items.map(function (r) { return r.running; }),
                [true, false], 'replayed rows keep their bools');
});

// ---- natural-key primary key ---------------------------------------------

function makeHostTree(db) {
    var q = new QSqlQuery(db);
    q.exec("CREATE TABLE host (name TEXT PRIMARY KEY, addr TEXT)");
    q.exec("INSERT INTO host VALUES ('alpha', '10.0.0.1')");
    return cli.tree({
        host: cli.resource({
            schema: { name: { type: 'string', required: true }, addr: 'string' },
            backend: cli.sql(db, 'host', { key: 'name' })
        })
    });
}

t.run("sql natural key: add returns the supplied key", function () {
    var h = makeHostTree(openDb());
    var env = h.exec('/host', 'add', { params: { name: 'beta', addr: '10.0.0.2' } });
    t.equal(env.ok, true, 'add ok');
    t.equal(env.items.length, 1, 'added row echoed');
    t.equal(env.items[0].id, 'beta', 'id is the natural key, not a rowid');
    t.equal(env.items[0].addr, '10.0.0.2', 'echoed row is the new one');
});

t.run("sql natural key: set renames the key and echoes the row", function () {
    var h = makeHostTree(openDb());
    var env = h.exec('/host', 'set', { selector: 'alpha', params: { name: 'gamma' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items[0].name, 'gamma', 'row re-read under the new key');
    t.equal(h.exec('/host', 'find', { where: { name: 'alpha' } }).items.length, 0, 'old key gone');
    var rm = h.exec('/host', 'remove', { selector: 'gamma' });
    t.equal(rm.ok, true, 'renamed row removable by its new key');
});

// ---- review slice 13: R13-12, R13-19 ---------------------------------------

t.run("sql: several rows, all or none", function () {
    var db = openDb(), q = new QSqlQuery(db);
    q.exec("CREATE TABLE u (id INTEGER PRIMARY KEY, name TEXT UNIQUE)");
    ["a", "b", "c"].forEach(function (n) { q.exec("INSERT INTO u (name) VALUES ('" + n + "')"); });
    var tr = cli.tree({ u: cli.resource({ schema: { name: "string" }, backend: cli.sql(db, "u") }) });
    function names() { return tr.exec("/u", "print").items.map(function (r) { return r.name; }).join(); }
    tr.dispatch("/u print");
    var r = tr.dispatchOk("/u set 0-2 name=same");
    t.ok(!r.ok && /UNIQUE.*no row changed/.test(r.text), r.text);
    t.equal(names(), "a,b,c", "as before");
    t.equal(tr.dispatchOk("/u remove 0-1").ok, true, "and when none fails");
    t.equal(names(), "c", "both gone");
    // With a transaction of the script open there is no second one, and it is not ended.
    q.exec("INSERT INTO u (name) VALUES ('d')");
    db.transaction();
    tr.dispatch("/u print");
    r = tr.dispatchOk("/u set 0,1 name=same");
    t.match(r.text, /row 2 of 2; 1 changed before it/, "says what is done");
    db.rollback();
    t.equal(names(), "c,d", "taken back by the script");
});

t.run("sql: names that need quotes, and wrong ones", function () {
    var db = openDb(), q = new QSqlQuery(db);
    q.exec('CREATE TABLE "my-net" ("my key" INTEGER PRIMARY KEY, "order" TEXT, "shell-port" INT)');
    var tr = cli.tree({
        n: cli.resource({ schema: { order: "string", "shell-port": "int" }, backend: cli.sql(db, "my-net", { key: "my key" }), nameField: "order" }),
        view: cli.resource({ schema: { order: "string" }, backend: cli.sql(db, '(SELECT * FROM "my-net")', { key: "my key" }) }),
        bad: cli.resource({ schema: { nope: "string" }, backend: cli.sql(db, "main.my_net") }),
        key: cli.resource({ schema: { order: "string", nope: "string" }, backend: cli.sql(db, "my-net", { key: "id" }) })
    });
    t.equal(tr.dispatchOk("/n add order=x shell-port=5").ok, true, "add");
    t.equal(tr.exec("/n", "set", { selector: "x", params: { "shell-port": 6 } }).items[0]["shell-port"], 6, "set");
    t.equal(tr.exec("/view", "print").items[0].order, "x", "SQL for a table");
    t.match(tr.dispatch("/bad print"), /no such table/, "the reason of the database");
    t.match(tr.dispatch("/key print"), /no column 'id'/, "a key that is no column");
    t.match(tr.dispatch("/key add nope=1"), /no column named nope/, "a field that is no column");
    t.equal(tr.dispatchOk("/n remove x").ok, true, "remove");
});

t.summary();
