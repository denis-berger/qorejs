// How long one tab waits for another (plans/020-wui.md §9.6a): all of them have the one thread.
// `ping` is what is timed; `busy`, `sql` and `json` block, and say how long in `last`, as
// "<op>=<ms>#<run>".
import QtQml
import Wui

Page {
    id: page
    title: "stall"
    property int pings: 0
    property int busyMs: 200
    property int rows: 100000
    property int runs: 0
    property string last: ""
    property var db: null

    function run(op, fn) {
        var t0 = Date.now();
        fn();
        page.last = op + "=" + (Date.now() - t0) + "#" + (++page.runs);
    }
    // A per-tab in-memory database under a unique connection name: QSqlDatabase
    // connections are process-wide, and every tab's Session shares the process.
    function sqlSetup() {
        var sql = require("qore:sql");
        var d = new sql.QSqlDatabase("QSQLITE", "stall-" + Math.random().toString(36).slice(2));
        d.setDatabaseName(":memory:");
        if (!d.open()) throw new Error("sqlite: " + d.lastError().text);
        var q = new sql.QSqlQuery(d);
        q.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, grp INTEGER, note TEXT)");
        q.exec("WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x + 1 FROM c WHERE x < "
               + page.rows + ") INSERT INTO t (grp, note) SELECT x % 97, hex(randomblob(16)) FROM c");
        page.db = d;
    }
    // An unindexed LIKE + GROUP BY: the shape of a log or history search.
    function sqlScan() {
        var sql = require("qore:sql");
        var q = new sql.QSqlQuery(page.db);
        q.exec("SELECT grp, COUNT(*) FROM t WHERE note LIKE '%A7%' GROUP BY grp ORDER BY 2 DESC");
        while (q.next()) {}
    }
    function jsonTrip() {
        var a = [];
        for (var i = 0; i < page.rows; i++) a.push({ id: i, name: "row" + i, on: i % 2 === 0 });
        JSON.parse(JSON.stringify(a));
    }

    Span { attrs: ({ "data-k": "pings" }); text: "pings=" + page.pings }
    Span { attrs: ({ "data-k": "last" }); text: page.last }
    Button { attrs: ({ "data-k": "ping" }); text: "ping"; onClicked: page.pings++ }
    Input { attrs: ({ "data-k": "ms" }); value: String(page.busyMs); onValueChanged: page.busyMs = Number(value) }
    Input { attrs: ({ "data-k": "rows" }); value: String(page.rows); onValueChanged: page.rows = Number(value) }
    Button {
        attrs: ({ "data-k": "busy" }); text: "busy"
        onClicked: page.run("busy", function () { var end = Date.now() + page.busyMs; while (Date.now() < end) {} })
    }
    Button { attrs: ({ "data-k": "sql-setup" }); text: "sql setup"; onClicked: page.run("sql-setup", page.sqlSetup) }
    Button { attrs: ({ "data-k": "sql" }); text: "sql"; onClicked: page.run("sql", page.sqlScan) }
    Button { attrs: ({ "data-k": "json" }); text: "json"; onClicked: page.run("json", page.jsonTrip) }
}
