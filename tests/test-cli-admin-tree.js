// examples/wui/admin-tree.js without a database, as on the demo page or in an image without
// the Sql plugin: the same users, as rows in memory. With SQLite: tui/test-wui-cliweb.sh.
var test = require("../lib/test.js");
var cli = require("../lib/cli.js");
var admin = require("../examples/wui/admin-tree.js");

function names(core) {
    return core.exec("/config/user", "print", {}).items.map(function (u) { return u.name; }).join();
}

test.run("the users are in memory", function () {
    var core = admin.build(cli, { db: null, device: null });
    test.equal(names(core), "root,ops,guest");
    var bad = core.exec("/config/user", "add", { params: { name: "No Good" } });
    test.ok(!bad.ok && bad.errors[0].field === "name", "the schema counts here, too");
    test.ok(core.exec("/config/user", "add", { params: { name: "alice" } }).ok);
    test.equal(names(core), "root,ops,guest,alice");
    test.equal(core.exec("/config/user", "print", {}).items[3].role, "viewer", "a default");
    test.equal(names(admin.build(cli, { db: null })), "root,ops,guest", "another tree has its own");
});
test.run("no device, no /config/device", function () {
    var core = admin.build(cli, {});
    test.ok(core.node("/config/user") && !core.node("/config/device"));
});
test.summary();
