// One command tree with three front-ends: the line CLI and the terminal view of
// examples/cli-admin.js, and the web page examples/wui/cli-admin.qml. The tree knows none of them
// (docs/qorejs/15-cli.md). It has one of each kind:
//
//   /system/status      singleton  live    (/proc/uptime, /proc/loadavg, /proc/meminfo)
//   /system/mounts      resource   live    (/proc/mounts, read-only rows)
//   /net/interface      resource   live    (/proc/net/dev counters)
//   /config/user        resource   sql     (a file: the same rows for everybody)
//   /config/device      singleton  qobject (AdminDevice.qml: a change shows at once)
//
// and two verbs: one with a schema, which is a form on the web, and one that takes any text.
//
//   var core = admin.build(cli, { db: admin.openDb(path), device: obj });
//
// Linux only. Without the plugin qore:sql, openDb() gives null and the users are in memory.

var USERS = [               // to begin with
    { name: "root", role: "admin", shell: "/bin/sh", state: "enabled" },
    { name: "ops", role: "operator", shell: "/bin/sh", state: "enabled" },
    { name: "guest", role: "viewer", shell: "/sbin/nologin", state: "disabled" }
];

function readProc(path) {
    // Not until atEnd(), which is true from the start in /proc.
    var f = new QFile(path);
    if (!f.open(QIODevice.ReadOnly)) return "";
    var text = f.readAll().toString();
    f.close();
    return text;
}

// The SQLite file of /config/user, made if it is not there; null without SQL. Each call opens a
// connection of its own, one for each tab of --serve-web.
function openDb(path) {
    var sql;
    try { sql = require("qore:sql"); } catch (e) {
        console.info("no qore:sql here: the users are in memory, and gone when this ends");
        return null;
    }
    var db = new sql.QSqlDatabase("QSQLITE");
    db.setDatabaseName(path);
    if (!db.open()) throw new Error("cannot open " + path + ": " + db.lastError().text);
    var q = new sql.QSqlQuery(db);
    q.exec("CREATE TABLE IF NOT EXISTS user (" +
           " id INTEGER PRIMARY KEY, name TEXT, role TEXT, shell TEXT, state TEXT)");
    q.exec("SELECT COUNT(*) FROM user");
    if (q.next() && Number(q.value(0)) === 0) {
        USERS.forEach(function (u) {
            q.prepare("INSERT INTO user (name, role, shell, state) VALUES (?, ?, ?, ?)");
            [u.name, u.role, u.shell, u.state].forEach(function (v, i) { q.bindValue(i, v); });
            q.exec();
        });
    }
    q.finish();
    return db;
}

function build(cli, ctx) {
    ctx = ctx || {};
    var tree = {
        system: {
            status: cli.singleton({
                schema: {
                    uptime:  { type: "int", readOnly: true },     // seconds
                    load1:   { type: "float", readOnly: true },
                    load5:   { type: "float", readOnly: true },
                    memFree: { type: "int", readOnly: true }      // MiB available
                },
                backend: cli.live(function () {
                    var up = readProc("/proc/uptime").trim().split(/\s+/);
                    var la = readProc("/proc/loadavg").trim().split(/\s+/);
                    var mi = readProc("/proc/meminfo").match(/MemAvailable:\s*(\d+)/);
                    return [{
                        id: "status",
                        uptime: Math.floor(parseFloat(up[0]) || 0),
                        load1: parseFloat(la[0]) || 0,
                        load5: parseFloat(la[1]) || 0,
                        memFree: mi ? Math.round(parseInt(mi[1], 10) / 1024) : 0
                    }];
                }),
                verbs: [
                    // Any text: it is in opts.args.
                    cli.verb("echo", function (node, opts) {
                        return (opts.args || []).join(" ") || "(nothing to echo)";
                    }, [], "echo the arguments back")
                ]
            }),
            mounts: cli.resource({
                schema: { mountpoint: "string", device: "string", fstype: "string", options: "string" },
                backend: cli.live(function () {
                    return readProc("/proc/mounts").split("\n").filter(function (l) { return l; })
                        .map(function (l) {
                            var p = l.split(" ");
                            return { mountpoint: p[1], device: p[0], fstype: p[2], options: p[3] };
                        });
                }, { key: "mountpoint" })
            })
        },
        net: {
            interface: cli.resource({
                schema: { name: "string", rxBytes: "int", txBytes: "int", rxPackets: "int", txPackets: "int" },
                backend: cli.live(function () {
                    return readProc("/proc/net/dev").split("\n").slice(2)
                        .filter(function (l) { return l.indexOf(":") > 0; })
                        .map(function (l) {
                            var name = l.slice(0, l.indexOf(":")).trim();
                            var f = l.slice(l.indexOf(":") + 1).trim().split(/\s+/);
                            return { name: name, rxBytes: Number(f[0]), rxPackets: Number(f[1]),
                                     txBytes: Number(f[8]), txPackets: Number(f[9]) };
                        });
                })
            })
        },
        config: {
            user: cli.resource({
                nameField: "name",
                schema: {
                    name:  { type: "string", required: true,
                             validate: function (v) { return /^[a-z_][a-z0-9_-]*$/.test(v) || "lowercase letters, digits, _ and -"; } },
                    role:  { type: "enum", values: ["admin", "operator", "viewer"], default: "viewer" },
                    shell: { type: "string", default: "/bin/sh" },
                    // No bool: SQLite would give 0 or 1.
                    state: { type: "enum", values: ["enabled", "disabled"], default: "enabled" }
                },
                backend: ctx.db ? cli.sql(ctx.db, "user") : cli.array(USERS)
            })
        }
    };
    if (ctx.device) {
        tree.config.device = cli.singleton({
            schema: {
                hostname:   { type: "string", validate: function (v) { return v.length > 0 || "required"; } },
                ntp:        "bool",
                brightness: { type: "int", min: 0, max: 100 }
            },
            backend: cli.qobject(ctx.device),
            verbs: [
                // With a schema: checked before run(), and a form on the web.
                cli.verb("restart", function (node, opts) {
                    return "would restart " + opts.params.service +
                           (opts.params.delay ? " in " + opts.params.delay + "s" : " now") + " (demo)";
                }, {
                    service: { type: "enum", values: ["network", "ntp", "logger"], required: true },
                    delay:   { type: "int", min: 0, max: 60, default: 0 }
                }, "restart a service")
            ]
        });
    }
    return cli.tree(tree);
}

module.exports = { build: build, openDb: openDb, readProc: readProc };
