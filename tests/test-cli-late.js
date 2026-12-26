#!/usr/bin/env qorejs
// Verbs of a CLI that return a promise: what they say comes when they are done, their failure
// too (plans/030-global-review.md, R15-4). And columns with characters of two cells (R15-3).
var cli = require("../lib/cli"), T = require("../lib/test.js");
function after(ms, how, value) {
    return function () { return new Promise(function (ok, no) { setTimeout(function () { (how ? ok : no)(value); }, ms); }); };
}
var bad = new Error("no probe");
var core = cli.tree(cli.container({
    verbs: [cli.verb("good", after(5, true, "done")), cli.verb("bad", after(10, false, bad)),
            cli.verb("told", after(15, true, { ok: false, errors: [{ msg: "refused" }] })),
            cli.verb("quiet", after(1, true))],
    children: { t: cli.resource({ schema: { name: "string", note: "string" },
                                  backend: cli.array([{ name: "✅ ok", note: "a" }, { name: "日本", note: "b" }, { name: "e\u0301", note: "c" }]) }) }
}));
T.run("columns", function () {
    var at = core.dispatch("/t print").split("\n").map(function (l) { return core.cellWidth(l.slice(0, l.search(/ [abc]\s*$| note/i))); });
    T.ok(at.every(function (n) { return n === at[0]; }), JSON.stringify(at));
    T.deepEqual(["✅ ok", "日本", "e\u0301", "abc", "\u{1F468}\u200D", ""].map(core.cellWidth), [5, 4, 1, 3, 2, 0]);
    core.dispatch("/");
});
var late = [];
T.run("at once", function () {
    T.equal(core.dispatch("good", function (s) { late.push(s); }), "");
    T.equal(core.dispatch("bad", function (s) { late.push(s); }), "");
    T.equal(core.dispatch("quiet", function (s) { late.push("said " + s); }), "");
    T.equal(core.exec("/", "good", {}).ok, true);
});
var told = core.dispatchOk("told"), file = core.replay("good\nbad\ntold\nquiet");
T.run("import", function () { T.deepEqual([file.ok, file.text], [true, "imported 4/4 command(s)"]); });
Promise.all([told.pending, file.pending, core.exec("/", "bad", {}).pending]).then(function (r) {
    T.run("later", function () {
        T.deepEqual(late, ["done", "failure — no probe"]);
        T.deepEqual(r[0], { ok: false, text: "failure — refused" });
        T.deepEqual(r[1], { ok: false, errors: [{ msg: "bad  ->  failure — no probe" }, { msg: "told  ->  failure — refused" }] });
        T.deepEqual(r[2], { ok: false, errors: [{ msg: "no probe" }] });
    });
    T.summary();
}).catch(function (e) { print("FAIL: " + e); exit(1); });
setTimeout(function () { print("FAIL: timeout"); exit(1); }, 5000);
