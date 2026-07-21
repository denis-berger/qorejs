#!/usr/bin/env qorejs
// examples/cli-sql.js — hierarchical CLI over a SQLite table (cli.sql backend).
//
// Same RouterOS-style modal CLI as cli-explorer.js, but the /interface resource
// is backed by cli.sql over a FILE (not :memory:) — so config survives across
// runs, the real payoff for embedded admin. Re-run the script: the rows you
// added last time are still there. The backend is interchangeable with
// cli.array — one declaration change, same print/add/set/remove/find/export.
//
// v1 note: BOOL fields don't round-trip through SQL (SQLite stores 0/1; the
// framework-side where/find filter mismatches 'true'), so this schema uses an
// enum `state` instead of a boolean `enabled`. See lib/cli.js sqlBackend docs.
//
// Usage: qorejs examples/cli-sql.js [db-path]   (default /tmp/qorejs-cli.sqlite)
// argv[0] is the script name (Node process.argv style, minus the binary);
// user args start at argv[1].

var cli = require("../lib/cli");
var { QSqlDatabase, QSqlQuery } = require("qore:sql");

var dbPath = argv[1] || "/tmp/qorejs-cli.sqlite";
var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(dbPath);
if (!db.open()) {
    console.error("open failed:", db.lastError().text);
    exit(1);
}

// Schema lives in the tree declaration; the table mirrors it. id is the
// auto INTEGER PK — kept out of the schema so it stays an internal row handle
// (like arrayBackend's id), addressed by name or print index, never shown.
var q = new QSqlQuery(db);
q.exec("CREATE TABLE IF NOT EXISTS interface (" +
       " id INTEGER PRIMARY KEY, name TEXT, type TEXT, state TEXT, mtu INT)");

var tree = cli.tree({
    interface: cli.resource({
        nameField: "name",
        schema: {
            name: "string",
            type: ["ethernet", "wireless", "loopback"],
            state: ["up", "down"],
            mtu: { type: "int", min: 576, default: 1500 }
        },
        backend: cli.sql(db, "interface")
    })
});

// Seed one row the first time only.
if (tree.exec("/interface", "print").items.length === 0) {
    tree.exec("/interface", "add", { params: { name: "eth0", type: "ethernet", state: "up", mtu: 1500 } });
}

// Print the path-aware prompt, run the line, echo any output.
function run(line) {
    console.log(tree.prompt() + line);
    var out = tree.dispatch(line);
    if (out) console.log(out);
}

console.log("qorejs cli over SQLite — " + dbPath + " (re-run to see it persist)");
console.log("---");

run("/interface");                                       // cd into the resource
run("print");                                            // current table
run("add name=wlan0 type=wireless state=up mtu=1500");   // create
run("add name=lo type=loopback state=up mtu=65536");     // create (loopback, large mtu)
run("print");
run("find type=wireless");                               // filter (sets indices)
run("set 0 state=down");                                 // update by print index
run("print");
run("set eth0 mtu=9000");                                // update by name
run("/interface export");                                // replayable script
console.log("---");
console.log("(rows persist in " + dbPath + " — rerun to see them again)");

db.close();
