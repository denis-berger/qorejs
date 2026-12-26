#!/usr/bin/env qorejs
//
// tests/test-cli-live.js — cli.live backend (lib/cli.js sequencing step 3c).
// Unit-tests the factory with a controllable readFn over a JS array the test
// mutates between reads (deterministic, portable), plus one gated /proc smoke
// check proving it hosts genuine live OS data. QtCore only — no // requires:.
var t = require("../lib/test");
var cli = require("../lib/cli");

// ---- controllable "live" source -------------------------------------------
// A network-interface-shaped array the test mutates to simulate OS state change.
var state = [
    { name: "eth0", up: true, mtu: 1500 },
    { name: "wlan0", up: false, mtu: 1500 }
];
function readInterfaces() {
    return state.map(function (x) { return Object.assign({}, x); });
}

var tree = cli.tree({
    net: cli.resource({
        nameField: "name",
        schema: { name: "string", up: "bool", mtu: "int" },
        backend: cli.live(readInterfaces)
    })
});

// ---- read path: list re-reads live, id is the natural key -----------------

t.run("live list reflects the source", function () {
    var env = tree.exec("/net", "print");
    t.equal(env.ok, true, "print ok");
    t.equal(env.items.length, 2, "two interfaces");
    t.equal(env.items[0].name, "eth0", "first name");
});

t.run("live id is the natural key (name)", function () {
    var env = tree.exec("/net", "print");
    t.equal(env.items[0].id, "eth0", "id decorated from opts.key/nameField");
    t.equal(env.items[1].id, "wlan0", "second id");
});

t.run("live list re-reads every call (mutation visible)", function () {
    state.push({ name: "lo", up: true, mtu: 65536 });
    var env = tree.exec("/net", "print");
    t.equal(env.items.length, 3, "new interface appears with no rebuild");
    state.pop();   // leave state tidy for later tests
});

t.run("live get filters a fresh read", function () {
    var env = tree.exec("/net", "find", { where: { name: "wlan0" } });
    t.equal(env.items.length, 1, "find by natural key");
    t.equal(env.items[0].up, false, "wlan0 up=false");
});

// ---- write path: read-only by default, opts.update enables set ------------

t.run("live add -> failure (read-only)", function () {
    var env = tree.exec("/net", "add", { params: { name: "x", up: true, mtu: 1 } });
    t.equal(env.ok, false, "add rejected");
});

t.run("live remove -> failure (read-only)", function () {
    var env = tree.exec("/net", "remove", { selector: "eth0" });
    t.equal(env.ok, false, "remove rejected");
});

t.run("live set -> failure without opts.update", function () {
    var env = tree.exec("/net", "set", { selector: "eth0", params: { mtu: 9000 } });
    t.equal(env.ok, false, "set rejected (read-only default)");
});

t.run("live set routes through opts.update", function () {
    var store = [{ name: "hostname", value: "box1" }];
    var d = cli.tree({
        host: cli.singleton({
            schema: { value: "string" },
            backend: cli.live(
                function () { return store.map(function (x) { return Object.assign({}, x); }); },
                {
                    key: "name",
                    update: function (id, patch) {
                        for (var i = 0; i < store.length; i++)
                            if (store[i].name === id) Object.assign(store[i], patch);
                        return Object.assign({}, store[0]);
                    }
                })
        })
    });
    d.dispatch("/host");
    d.dispatch("set value=box2");           // singleton set, no selector
    t.equal(store[0].value, "box2", "opts.update wrote through");
    t.equal(d.dispatch("/host print").indexOf("box2") >= 0, true, "print sees the write");
});

// ---- schema: opts.schema surfaces, node declaration wins ------------------

t.run("live opts.schema surfaces via backend.schema()", function () {
    var backend = cli.live(function () { return [{ k: "a", n: 1 }]; }, { key: "k", schema: { k: "string", n: "int" } });
    var d = cli.tree({ x: cli.resource({ backend: backend }) });
    var names = d.node("/x").schema.map(function (f) { return f.name; });
    t.ok(names.indexOf("k") >= 0 && names.indexOf("n") >= 0, "schema came from opts.schema (no node decl)");
});

t.run("live node schema overrides opts.schema", function () {
    var backend = cli.live(function () { return [{ k: "a", n: 1 }]; }, { key: "k", schema: { k: "string", n: "int" } });
    var d = cli.tree({ x: cli.resource({ schema: { k: "string" }, backend: backend }) });
    t.equal(d.node("/x").schema.length, 1, "node-declared subset wins");
    t.equal(d.node("/x").schema[0].name, "k", "only the declared field");
});

// ---- real OS smoke (gated: skip cleanly if /proc absent) ------------------

function procAvailable() {
    var f = new QFile("/proc/self/status");
    var ok = f.open(QIODevice.ReadOnly);
    if (ok) f.close();
    return ok;
}

t.run("live over real /proc/self/status", function () {
    if (!procAvailable()) return;            // off-Linux / no /proc — skip
    var d = cli.tree({
        proc: cli.singleton({
            schema: { vmsize: "int", pid: "int" },
            backend: cli.live(function () {
                var f = new QFile("/proc/self/status");
                f.open(QIODevice.ReadOnly);
                var text = f.readAll().toString();   // ArrayBuffer -> UTF-8 (quirk #14: no atEnd gate)
                f.close();
                var row = {};
                var m1 = text.match(/VmSize:\s*(\d+)/);
                var m2 = text.match(/Pid:\s*(\d+)/);
                if (m1) row.vmsize = parseInt(m1[1], 10);
                if (m2) row.pid = parseInt(m2[1], 10);
                return [row];
            })
        })
    });
    var env = d.exec("/proc", "print");
    t.equal(env.ok, true, "/proc print ok");
    t.ok(env.items[0].pid > 0, "pid parsed from live /proc");
    t.ok(env.items[0].vmsize > 0, "vmsize parsed from live /proc");
});

// ---- review finding R13-25 -------------------------------------------------

t.run("live: the rows of the script stay as they are", function () {
    var rows = [{ name: "a" }, null, "x"];
    var d = cli.tree({ l: cli.resource({ schema: { name: "string" }, backend: cli.live(function () { return rows; }, { update: function (id) { return { name: id }; } }) }) });
    t.equal(d.exec("/l", "print").items.length, 1, "what is no row is left out");
    t.deepEqual(rows, [{ name: "a" }, null, "x"], "no id written into them");
    t.match(d.dispatch("/l add name=b"), /cannot be added/, "not 'read-only': set works");
    t.equal(d.dispatchOk("/l set a name=c").ok, true, "set");
});

t.run("live: a function that returns no array", function () {
    [undefined, null, "text", 5].forEach(function (v) {
        var d = cli.tree({ l: cli.resource({ schema: { name: "string" }, backend: cli.live(function () { return v; }) }) });
        t.match(d.dispatch("/l print"), /returned no array/, String(v));
    });
});

t.summary();
