#!/usr/bin/env qorejs
//
// tests/test-cli-import.js — `import` verb + `tree.replay` (lib/cli.js step 4
// remainder). Closes the export/import round-trip: export emits CLI command
// lines, import replays them through dispatch. QtCore only — no // requires:.
var t = require("../lib/test");
var cli = require("../lib/cli");

// Shared tree shape, used for both the source (populated) and the destination
// (empty, then filled by replay).
function treeDef() {
    return {
        ifaces: cli.resource({
            nameField: "name",
            schema: { name: "string", type: ["eth", "wlan"], mtu: "int" },
            backend: cli.array([])
        }),
        sys: { host: cli.singleton({ schema: { name: "string" }, backend: cli.array([{}]) }) }
    };
}

// Strip the backend-internal id so two trees' rows compare by schema fields.
function view(items) {
    return items.map(function (it) {
        var o = {};
        for (var k in it) if (k !== "id") o[k] = it[k];
        return o;
    });
}

// ---- round-trip via tree.replay (no file) ---------------------------------

t.run("export then replay reproduces resources", function () {
    var src = cli.tree(treeDef());
    src.dispatch("/ifaces add name=eth0 type=eth mtu=1500");
    src.dispatch("/ifaces add name=wlan0 type=wlan mtu=1500");
    var script = src.dispatch("/ export");

    var dst = cli.tree(treeDef());
    var env = dst.replay(script);
    t.equal(env.ok, true, "replay ok");
    t.equal(env.text, "imported 2/2 command(s)", "2 add lines (empty singleton emits no set)");

    t.deepEqual(view(dst.exec("/ifaces", "print").items),
                [{ name: "eth0", type: "eth", mtu: 1500 },
                 { name: "wlan0", type: "wlan", mtu: 1500 }],
                "ifaces round-tripped");
});

t.run("replay applies singleton set lines", function () {
    var src = cli.tree(treeDef());
    src.dispatch("/sys/host set name=router1");
    var script = src.dispatch("/ export");

    var dst = cli.tree(treeDef());
    dst.replay(script);
    t.equal(dst.exec("/sys/host", "print").items[0].name, "router1", "singleton set replayed");
});

t.run("replay is idempotent-ish from any cwd", function () {
    // Exported lines are absolute; replay runs from root regardless of cwd.
    var src = cli.tree(treeDef());
    src.dispatch("/ifaces add name=eth0 type=eth mtu=1500");
    var script = src.dispatch("/ifaces export");
    var dst = cli.tree(treeDef());
    dst.dispatch("/sys");              // cwd somewhere else
    var env = dst.replay(script);
    t.equal(env.ok, true, "absolute-path lines replay from any cwd");
    t.equal(dst.exec("/ifaces", "print").items.length, 1, "landed in /ifaces");
});

// ---- comment / blank handling --------------------------------------------

t.run("replay skips blank and # comment lines", function () {
    var dst = cli.tree(treeDef());
    var env = dst.replay("# header comment\n\n  \n/ifaces add name=eth0 type=eth mtu=1500\n");
    t.equal(env.ok, true, "ok");
    t.equal(env.text, "imported 1/1 command(s)", "only the one real line ran");
    t.equal(dst.exec("/ifaces", "print").items.length, 1, "the add landed");
});

// ---- failure accumulation (design #13) -----------------------------------

t.run("replay accumulates failures and keeps going", function () {
    var dst = cli.tree(treeDef());
    var env = dst.replay(
        "/ifaces add name=eth0 type=eth mtu=1500\n" +
        "/ifaces add name=eth1 type=zzz mtu=1500\n" +   // bad enum value
        "/ifaces add name=eth2 type=eth mtu=1500\n");
    t.equal(env.ok, false, "one failure -> ok:false");
    t.equal(env.text, "imported 2/3 command(s)", "the two good lines still ran");
    t.ok(env.errors.length === 1 && /eth1/.test(env.errors[0].msg), "failure cites the bad line");
    t.equal(dst.exec("/ifaces", "print").items.length, 2, "eth0 + eth2 landed");
});

// ---- import verb via file -------------------------------------------------

function writeFile(path, text) {
    var f = new QFile(path);
    f.open(QIODevice.WriteOnly);
    var ts = new QTextStream(f);
    ts.write(text);
    ts.flush();
    f.close();
}

t.run("import verb reads a file and replays it", function () {
    var path = "/tmp/qorejs-cli-import-" + Sys.pid + ".rsc";
    writeFile(path, "/ifaces add name=eth0 type=eth mtu=1500\n/ifaces add name=wlan0 type=wlan mtu=1500\n");
    var dst = cli.tree(treeDef());
    var env = dst.exec("/", "import", { params: { file: path } });
    t.equal(env.ok, true, "import ok");
    t.equal(env.text, "imported 2/2 command(s)", "both lines ran");
    t.equal(dst.exec("/ifaces", "print").items.length, 2, "rows landed");
    // via dispatch too (file= parsed by the grammar)
    t.match(cli.tree(treeDef()).dispatch("/ import file=" + path), /imported 2\/2/, "dispatch import works");
    new QFile(path).remove();
});

t.run("import verb without file= -> failure", function () {
    var dst = cli.tree(treeDef());
    var env = dst.dispatch("/ import");
    t.match(env, /failure/, "missing file= renders as failure");
});

t.run("import listed in verbs + help", function () {
    var d = cli.tree({ x: cli.resource({ schema: { name: "string" } }) });
    t.match(d.dispatch("/x ?"), /import/, "import shown in node help");
    t.match(d.dispatch("/x import ?"), /replay/, "import verb help");
});

t.run("recursive import terminates with failure, no hang", function () {
    var path = "/tmp/qorejs-cli-import-self-" + Sys.pid + ".rsc";
    writeFile(path, "/ import file=" + path + "\n");
    var d = cli.tree(treeDef());
    var env = d.exec("/", "import", { params: { file: path } });
    t.equal(env.ok, false, "cycle reported as failure");
    t.match(env.errors[0].msg, /nested deeper/, "depth-cap message surfaced");
    new QFile(path).remove();
});

t.run("replay failure accounting uses envelope ok, not text prefix", function () {
    // A custom verb whose SUCCESSFUL output starts with the word "failure"
    // must not count as a replay error (the old prefix sniffing miscounted).
    var d = cli.tree({
        x: cli.resource({
            schema: { name: "string" },
            verbs: [cli.verb("boom", function () { return "failure is an option here"; })]
        })
    });
    var env = d.replay("/x boom\n/x add name=a\n");
    t.equal(env.ok, true, "no false failure");
    t.equal(env.text, "imported 2/2 command(s)", "both lines counted as ok");
});

// ---- review slice 13: R13-5, R13-21 ----------------------------------------

t.run("every text comes back", function () {
    var src = cli.tree(treeDef()), dst = cli.tree(treeDef());
    ["My Host", "x mtu=9", '"', 'a"b c', "a\\b c", "", "line\nbreak", "tab\t", " lead", "nbsp\u00a0", "\ufeff", "#x", "?"].forEach(function (n) {
        src.exec("/ifaces", "add", { params: { name: n, mtu: 1 } });
    });
    var env = dst.replay(src.dispatch("export"));
    t.equal(env.ok, true, JSON.stringify(env.errors));
    t.deepEqual(view(dst.exec("/ifaces", "print").items), view(src.exec("/ifaces", "print").items), "the same rows");
});

t.run("a script leaves the user where they are", function () {
    var dst = cli.tree(treeDef());
    dst.dispatch("/ifaces add name=a");
    dst.dispatch("/ifaces add name=b");
    dst.dispatch("/ifaces print where name=b");
    dst.dispatch("/sys");
    var env = dst.replay("/ifaces\nadd name=c\nprint\njs\nvar replayed = `x\n  y`\n.exit\n/ifaces add name=d\njs");
    t.equal(env.ok, true, JSON.stringify(env.errors));
    t.equal(replayed, "x\n  y", "blanks in a text of the block");
    t.equal(dst.prompt(), "[cli] /sys> ", "path and mode");
    t.equal(dst.exec("/ifaces", "print", { where: { name: "d" } }).items.length, 1, "after the block it goes on");
    t.match(dst.replay("js\nfunction f() {").errors[0].msg, /ends inside/, "a block left open");
    t.equal(dst.prompt(), "[cli] /sys> ", "again");
});

t.run("the summary is there with errors too", function () {
    var dst = cli.tree(treeDef());
    var path = "/tmp/qorejs cli import " + Sys.pid + ".txt", q = new QFile(path);
    q.open(QIODevice.WriteOnly); q.write("/ifaces add name=a\n/ifaces bogus\n"); q.close();
    var out = dst.dispatchOk('import "' + path + '"');
    var other = dst.dispatchOk('import file="' + path + '"');
    q.remove();
    t.ok(!out.ok && /bogus/.test(out.text) && /imported 1\/2/.test(out.text), out.text);
    t.match(other.text, /imported 1\/2/, "file= with quotes");
    t.match(dst.dispatch("import a b"), /unexpected 'b'/, "a path without quotes");
});

t.summary();
