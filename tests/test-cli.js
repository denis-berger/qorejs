#!/usr/bin/env qorejs
// tests/test-cli.js — hierarchical CLI framework (lib/cli.js).
// Rung-by-rung: this file grows as dispatch/complete/help land.
// QtCore only — pure JS, no // requires: directive.
var t = require("../lib/test");
var cli = require("../lib/cli");

// Shared fixture: a small fake config tree.
var tree = cli.tree({
    interface: cli.resource({
        schema: {
            name: 'string',
            type: ['ethernet', 'wireless'],
            running: 'bool'
        },
        backend: cli.array([
            { name: 'eth0', type: 'ethernet', running: true },
            { name: 'wlan0', type: 'wireless', running: false }
        ])
    }),
    system: {
        identity: cli.singleton({ schema: { name: 'string' } })
    }
});

// ---- Rung 1: model + renderer --------------------------------------------

t.run("schema string -> bag", function () {
    var fields = tree.node('/interface').schema;
    t.equal(fields[0].name, 'name', 'first field is name');
    t.equal(fields[0].type, 'string', 'string normalized to bag');
});

t.run("schema array -> enum bag", function () {
    var typeField = null;
    var fields = tree.node('/interface').schema;
    for (var i = 0; i < fields.length; i++) {
        if (fields[i].name === 'type') typeField = fields[i];
    }
    t.ok(typeField, 'type field present');
    t.equal(typeField.type, 'enum', 'array normalized to enum');
    t.deepEqual(typeField.values, ['ethernet', 'wireless'], 'enum values carried');
});

t.run("bad schema type throws at build", function () {
    t.throws(function () {
        cli.tree({ x: cli.resource({ schema: { f: 'bogus' } }) });
    }, 'unknown field type throws at tree-build');
});

t.run("enum with empty values throws", function () {
    t.throws(function () {
        cli.tree({ x: cli.resource({ schema: { f: [] } }) });
    }, 'empty enum values throws');
});

t.run("print returns structured envelope", function () {
    var env = tree.exec('/interface', 'print');
    t.equal(env.ok, true, 'print ok');
    t.ok(env.items && env.items.length === 2, 'two items listed');
    t.ok(env.schema && env.schema.length === 3, 'schema has 3 fields');
});

t.run("print where filters framework-side", function () {
    var env = tree.exec('/interface', 'print', { where: { type: 'wireless' } });
    t.equal(env.ok, true, 'where ok');
    t.equal(env.items.length, 1, 'one wireless interface');
    t.equal(env.items[0].name, 'wlan0', 'correct item');
});

t.run("container print lists children", function () {
    var env = tree.exec('/system', 'print');
    t.equal(env.ok, true, 'container print ok');
    t.equal(env.items.length, 1, 'one child (identity)');
    t.equal(env.items[0].name, 'identity', 'child name');
});

t.run("render table formats header + rows", function () {
    var env = tree.exec('/interface', 'print');
    var out = cli.render(env);
    t.match(out, /name/, 'header has name column');
    t.match(out, /eth0/, 'row has eth0');
    t.match(out, /wlan0/, 'row has wlan0');
});

t.run("singleton print is one empty row", function () {
    var env = tree.exec('/system/identity', 'print');
    t.equal(env.ok, true, 'singleton print ok');
    t.equal(env.items.length, 1, 'one stub row');
});

t.run("unknown path -> error envelope", function () {
    var env = tree.exec('/nope', 'print');
    t.equal(env.ok, false, 'bad path not ok');
    t.ok(env.errors && env.errors.length === 1, 'one error');
});

t.run("unknown verb -> error envelope", function () {
    var env = tree.exec('/interface', 'bogusverb');
    t.equal(env.ok, false, 'bad verb not ok');
    t.match(env.errors[0].msg, /unknown verb/, 'unknown verb message');
});

t.run("render error envelope", function () {
    var env = tree.exec('/nope', 'print');
    var out = cli.render(env);
    t.match(out, /failure/, 'rendered error starts with failure');
});

// ---- Rung 2: grammar + dispatch + prompt ---------------------------------
// cwd-dependent tests use a fresh tree each time so order never matters.

function navTree() {
    return cli.tree({
        interface: cli.resource({
            schema: { name: 'string', type: ['ethernet', 'wireless'], running: 'bool' },
            backend: cli.array([
                { name: 'eth0', type: 'ethernet', running: true },
                { name: 'wlan0', type: 'wireless', running: false }
            ])
        }),
        system: { identity: cli.singleton({ schema: { name: 'string' } }) }
    });
}

t.run("dispatch absolute path navigates (prompt)", function () {
    var d = navTree();
    d.dispatch('/interface');
    t.equal(d.prompt(), '[cli] /interface> ', 'prompt reflects cd');
});

t.run("dispatch '..' navigates up", function () {
    var d = cli.tree({ a: { b: cli.resource({ schema: { x: 'string' }, backend: cli.array([]) }) } });
    d.dispatch('/a/b');
    t.equal(d.prompt(), '[cli] /a/b> ', 'cd down');
    d.dispatch('..');
    t.equal(d.prompt(), '[cli] /a> ', '.. up');
});

t.run("dispatch relative multi-hop", function () {
    var d = cli.tree({ a: { b: cli.resource({ schema: { x: 'string' }, backend: cli.array([]) }) } });
    d.dispatch('/a');
    d.dispatch('b');
    t.equal(d.prompt(), '[cli] /a/b> ', 'relative cd');
});

t.run("dispatch '/' returns to root", function () {
    var d = navTree();
    d.dispatch('/system/identity');
    d.dispatch('/');
    t.equal(d.prompt(), '[cli] /> ', 'root prompt');
});

t.run("dispatch print renders table", function () {
    var d = navTree();
    t.match(d.dispatch('/interface print'), /eth0/, 'renders eth0');
});

t.run("dispatch print at cwd", function () {
    var d = navTree();
    d.dispatch('/interface');
    t.match(d.dispatch('print'), /wlan0/, 'print at cwd');
});

t.run("dispatch print where filters", function () {
    var d = navTree();
    var out = d.dispatch('/interface print where type=wireless');
    t.match(out, /wlan0/, 'wireless kept');
    t.ok(!/eth0/.test(out), 'eth0 filtered');
});

t.run("dispatch print where bool coerces", function () {
    var d = navTree();
    var out = d.dispatch('/interface print where running=true');
    t.match(out, /eth0/, 'running=true matches bool true');
    t.ok(!/wlan0/.test(out), 'wlan0 excluded');
});

t.run("dispatch unknown path -> failure", function () {
    var d = navTree();
    var out = d.dispatch('/nope');
    t.match(out, /failure/, 'failure line');
    t.match(out, /no such path/, 'path msg');
});

t.run("names every object has are no paths", function () {
    var d = navTree();
    ['/constructor', '/interface/toString', '/__proto__'].forEach(function (p) {
        t.equal(d.node(p), null, p);
        t.match(d.dispatch(p), /no such path/, p);
    });
    t.match(d.dispatch('constructor'), /unknown verb/, 'a bare word');
});

t.run("dispatch unknown verb -> failure", function () {
    var d = navTree();
    var out = d.dispatch('/interface bogusverb');
    t.match(out, /failure/, 'failure line');
    t.match(out, /unknown verb/, 'verb msg');
});

t.run("dispatch verb does not change cwd", function () {
    var d = navTree();
    d.dispatch('/system');
    d.dispatch('identity print');
    t.equal(d.prompt(), '[cli] /system> ', 'cwd unchanged after verb');
});

t.run("dispatch empty line is a no-op", function () {
    var d = navTree();
    d.dispatch('/interface');
    d.dispatch('');
    t.equal(d.prompt(), '[cli] /interface> ', 'cwd stays');
});

// ---- Rung 3: completion --------------------------------------------------

t.run("complete child prefix (absolute)", function () {
    var d = navTree();
    var r = d.complete('/inter', 6);
    t.deepEqual(r.candidates, ['interface'], 'interface only');
    t.equal(r.prefix, 'inter', 'prefix');
    t.equal(r.common, 'interface', 'common');
    t.equal(r.start, 1, 'start after leading /');
});

t.run("complete bare at root lists children + verb", function () {
    var d = navTree();
    var r = d.complete('', 0);
    t.ok(r.candidates.indexOf('interface') >= 0, 'interface listed');
    t.ok(r.candidates.indexOf('system') >= 0, 'system listed');
    t.ok(r.candidates.indexOf('print') >= 0, 'print listed');
});

t.run("complete verb at resource", function () {
    var d = navTree();
    var r = d.complete('/interface ', 11);
    // js is excluded here: it is path-prefixed (`/interface ` precedes the verb),
    // and js is a first-token-only global command. export/import stay (they are
    // genuinely path-scoped — they act on this node's subtree).
    t.deepEqual(r.candidates, ['add', 'export', 'find', 'import', 'print', 'remove', 'set'], 'CRUD verbs + export/import at resource (no path-prefixed js)');
});

t.run("slash-path completion drills containers with a trailing /", function () {
    var d = navTree();
    // `system` is a container -> completes with '/' so Tab keeps drilling.
    t.deepEqual(d.complete('/sys', 4).candidates, ['system/'],
        'container child gets a trailing slash in slash mode');
    // `identity` is a singleton (leaf) -> no slash, host adds a space.
    t.deepEqual(d.complete('/system/id', 10).candidates, ['identity'],
        'singleton (leaf) child gets no slash');
    // Relative (space-style) navigation never adds a slash — segments are
    // space-separated (`system identity print`), where a '/' wouldn't resolve.
    t.deepEqual(d.complete('sys', 3).candidates, ['system'],
        'relative container completion has no slash');
});

t.run("complete verb prefix", function () {
    var d = navTree();
    var r = d.complete('/interface p', 12);
    t.deepEqual(r.candidates, ['print'], 'print matches p');
    t.equal(r.common, 'print', 'common');
    t.equal(r.prefix, 'p', 'prefix');
});

t.run("complete at container lists children + verb", function () {
    var d = navTree();
    var r = d.complete('/system ', 8);
    t.ok(r.candidates.indexOf('identity') >= 0, 'identity listed');
    t.ok(r.candidates.indexOf('print') >= 0, 'print listed');
});

t.run("complete after verb is empty (arg pos deferred)", function () {
    var d = navTree();
    var r = d.complete('/interface print ', 17);
    t.deepEqual(r.candidates, [], 'no arg completion in explorer');
});

t.run("complete nested path prefix", function () {
    var d = navTree();
    var r = d.complete('/system/id', 10);   // 'id' matches the child, not the `import` verb
    t.deepEqual(r.candidates, ['identity'], 'identity');
    t.equal(r.common, 'identity', 'common');
});

t.run("complete shape mirrors repl.complete", function () {
    var d = navTree();
    var r = d.complete('/inter', 6);
    t.ok(typeof r.start === 'number', 'start is number');
    t.ok(typeof r.prefix === 'string', 'prefix is string');
    t.ok(typeof r.common === 'string', 'common is string');
    t.equal(Object.prototype.toString.call(r.candidates), '[object Array]', 'candidates is array');
});

// ---- Rung 4: help + '?' handling ----------------------------------------

t.run("help at container lists submenus + commands", function () {
    var d = navTree();
    var out = d.help('/system');
    t.match(out, /Submenus/, 'has Submenus');
    t.match(out, /identity/, 'lists identity child');
    t.match(out, /Commands/, 'has Commands');
    t.match(out, /print/, 'lists print');
});

t.run("help at resource lists commands + fields", function () {
    var d = navTree();
    var out = d.help('/interface');
    t.match(out, /Commands/, 'has Commands');
    t.match(out, /Fields/, 'has Fields');
    t.match(out, /name/, 'field name');
    t.match(out, /running/, 'field running');
});

t.run("help for print verb", function () {
    var d = navTree();
    var out = d.help('/interface print');
    t.match(out, /print — list items/, 'verb summary');
    t.match(out, /where/, 'mentions where');
});

t.run("dispatch '?' shows node help", function () {
    var d = navTree();
    var out = d.dispatch('/interface ?');
    t.match(out, /Fields/, 'help via dispatch');
});

t.run("dispatch 'verb ?' shows verb help", function () {
    var d = navTree();
    var out = d.dispatch('/interface print ?');
    t.match(out, /print — list items/, 'verb help via dispatch');
});

t.run("dispatch '?' does not change cwd", function () {
    var d = navTree();
    d.dispatch('/interface');
    d.dispatch('?');
    t.equal(d.prompt(), '[cli] /interface> ', 'cwd unchanged by help');
});

// ---- Rung 5: hardening (empty result, error envelopes) -------------------

t.run("empty resource print is ok with no items", function () {
    var d = cli.tree({ x: cli.resource({ schema: { name: 'string' }, backend: cli.array([]) }) });
    var env = d.exec('/x', 'print');
    t.equal(env.ok, true, 'empty is not an error');
    t.deepEqual(env.items, [], 'items empty');
    t.ok(env.schema.length === 1, 'schema still present');
});

t.run("render empty table shows header only", function () {
    var d = cli.tree({ x: cli.resource({ schema: { name: 'string' }, backend: cli.array([]) }) });
    var out = d.dispatch('/x print');
    t.match(out, /name/, 'header shown');
    t.ok(!/failure/.test(out), 'not a failure');
});

t.run("exec error envelope carries errors array", function () {
    var env = tree.exec('/nope', 'print');
    t.equal(env.ok, false, 'not ok');
    t.ok(env.errors[0].msg, 'error has a message');
});

// ---- CRUD rung A: backend + validation + add ----------------------------
// (add/set/remove/find — sequencing step 2)

function crudTree() {
    return cli.tree({
        interface: cli.resource({
            schema: {
                name: { type: 'string', required: true },
                type: ['ethernet', 'wireless'],
                mtu: { type: 'int', min: 576, max: 9216, default: 1500 },
                running: 'bool',
                flags: { type: 'string', readOnly: true }
            },
            backend: cli.array([
                { name: 'eth0', type: 'ethernet', mtu: 1500, running: true }
            ])
        })
    });
}

t.run("add coerces values + applies defaults + assigns id", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet', running: 'true' } });
    t.equal(env.ok, true, 'add ok');
    t.equal(env.items[0].name, 'eth1', 'name stored');
    t.equal(env.items[0].running, true, 'bool coerced');
    t.equal(env.items[0].mtu, 1500, 'default applied');
    t.ok(env.items[0].id !== undefined, 'id assigned');
});

t.run("add int field coerces to number", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', mtu: '2000' } });
    t.equal(env.ok, true, 'ok');
    t.equal(env.items[0].mtu, 2000, 'mtu numeric');
});

t.run("add appears in subsequent print", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'eth2', type: 'wireless' } });
    var p = d.exec('/interface', 'print');
    t.equal(p.items.length, 2, 'now two items');
});

t.run("add rejects bad enum", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', type: 'bogus' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /not in/, 'enum message');
});

t.run("add rejects missing required", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { type: 'ethernet' } });
    t.equal(env.ok, false, 'rejected');
    var found = false;
    for (var i = 0; i < env.errors.length; i++) {
        if (env.errors[i].field === 'name') found = true;
    }
    t.ok(found, 'required error attributes name field');
});

t.run("add rejects unknown field", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', bogus: 'y' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /unknown field/, 'unknown field message');
});

t.run("add rejects readOnly field", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', flags: 'f' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /read-only/, 'readOnly message');
});

t.run("add rejects out-of-range int", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', mtu: '10' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /min/, 'min message');
});

t.run("add accumulates multiple errors", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { type: 'bogus', mtu: '10' } });
    t.equal(env.ok, false, 'rejected');
    t.ok(env.errors.length >= 3, '3+ errors accumulated (name required, enum, min)');
});

// ---- CRUD rung B: selectors + set + remove ------------------------------

t.run("set by index after print", function () {
    var d = crudTree();
    d.exec('/interface', 'print', {});              // establish lastPrintOrder
    var env = d.exec('/interface', 'set', { selector: '0', params: { mtu: '1400' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items[0].mtu, 1400, 'mtu updated');
});

t.run("set by name (no prior print needed)", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'set', { selector: 'eth0', params: { running: 'no' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items[0].running, false, 'bool coerced + updated');
});

t.run("set range", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet' } });
    d.exec('/interface', 'add', { params: { name: 'eth2', type: 'ethernet' } });
    d.exec('/interface', 'print', {});              // 3 items: 0,1,2
    var env = d.exec('/interface', 'set', { selector: '0-1', params: { running: 'true' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items.length, 2, 'range hit 2 items');
});

t.run("set comma list", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet' } });
    d.exec('/interface', 'add', { params: { name: 'eth2', type: 'ethernet' } });
    d.exec('/interface', 'print', {});
    var env = d.exec('/interface', 'set', { selector: '0,2', params: { running: 'true' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items.length, 2, 'list hit 2 items');
});

t.run("set validates patch", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'set', { selector: 'eth0', params: { type: 'bogus' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /not in/, 'enum message');
});

t.run("set rejects readOnly field", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'set', { selector: 'eth0', params: { flags: 'x' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /read-only/, 'readOnly message');
});

t.run("set index without prior print fails", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'set', { selector: '0', params: { mtu: '1400' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /no prior print/, 'needs print first');
});

// Review finding R13-1: it took the row with that number from the print of another node,
// and its id named some row here.
t.run("an index counts in the print of the same node", function () {
    var tr = cli.tree({
        a: cli.resource({ schema: { name: "string" }, backend: cli.array([{ name: "a0" }, { name: "a1" }]) }),
        b: cli.resource({ schema: { name: "string" }, backend: cli.array([{ name: "b0" }, { name: "b1" }]) })
    });
    tr.dispatch("/b print where name=b1");
    ["/a remove 0", "/a set 0 name=x", "/a remove 0-1"].forEach(function (line) {
        t.equal(tr.dispatchOk(line).ok, false, line + " after a print of /b");
    });
    tr.dispatch("/ print");
    t.equal(tr.dispatchOk("/a remove 0").ok, false, "after a print of the container");
    t.equal(tr.exec("/a", "print").items.length, 2, "nothing removed");
    tr.dispatch("/a print");
    t.equal(tr.dispatchOk("/a remove 0").ok, true, "after a print of /a");
    t.equal(tr.exec("/a", "print").items[0].name, "a1", "the first one is gone");
});

t.run("set index out of range fails", function () {
    var d = crudTree();
    d.exec('/interface', 'print', {});              // 1 item
    var env = d.exec('/interface', 'set', { selector: '5', params: { mtu: '1400' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /out of range/, 'range message');
});

t.run("set unknown name fails", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'set', { selector: 'nope', params: { mtu: '1400' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /no item named/, 'name message');
});

t.run("remove by index", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet' } });
    d.exec('/interface', 'print', {});
    var env = d.exec('/interface', 'remove', { selector: '0' });
    t.equal(env.ok, true, 'remove ok');
    t.equal(env.items.length, 1, 'one removed');
    t.equal(d.exec('/interface', 'print').items.length, 1, 'one remains');
});

t.run("remove by name", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'remove', { selector: 'eth0' });
    t.equal(env.ok, true, 'remove ok');
    t.equal(d.exec('/interface', 'print').items.length, 0, 'none remain');
});

// ---- ids selector: a view names the row it rendered (plans/done/024-cli-wui.md §4.1)

t.run("set by id (no prior print needed)", function () {
    var d = crudTree();
    var id = d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet' } }).items[0].id;
    var env = d.exec('/interface', 'set', { ids: [id], params: { mtu: '1400' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items.length, 1, 'one row');
    t.equal(env.items[0].name, 'eth1', 'the named row');
    t.equal(env.items[0].mtu, 1400, 'mtu updated');
});

t.run("id survives a list change that shifts indices", function () {
    // The race an index selector loses: the view printed [eth0, eth1], the
    // user picked row 1 (eth1), then eth0 vanished before the click landed.
    var d = crudTree();
    var eth1 = d.exec('/interface', 'add', { params: { name: 'eth1', type: 'ethernet' } }).items[0].id;
    d.exec('/interface', 'print', {});
    d.exec('/interface', 'remove', { selector: 'eth0' });
    var env = d.exec('/interface', 'remove', { ids: [eth1] });
    t.equal(env.ok, true, 'remove ok');
    t.equal(env.items[0].name, 'eth1', 'removed the row the id named');
    t.equal(d.exec('/interface', 'print').items.length, 0, 'none remain');
});

t.run("ids match opaque ids by string", function () {
    var d = crudTree();
    var id = d.exec('/interface', 'print').items[0].id;
    var env = d.exec('/interface', 'set', { ids: [String(id)], params: { running: 'no' } });
    t.equal(env.ok, true, 'string form of a numeric id matches');
    t.equal(env.items[0].running, false, 'updated');
});

t.run("missing id fails, never hits a neighbour", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'remove', { ids: [999] });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /no longer exists/, 'missing-row message');
    t.equal(d.exec('/interface', 'print').items.length, 1, 'nothing removed');
});

t.run("one missing id fails the whole call", function () {
    var d = crudTree();
    var id = d.exec('/interface', 'print').items[0].id;
    var env = d.exec('/interface', 'remove', { ids: [id, 999] });
    t.equal(env.ok, false, 'rejected');
    t.equal(d.exec('/interface', 'print').items.length, 1, 'nothing removed');
});

t.run("duplicate ids collapse", function () {
    var d = crudTree();
    var id = d.exec('/interface', 'print').items[0].id;
    var env = d.exec('/interface', 'set', { ids: [id, id], params: { mtu: '1400' } });
    t.equal(env.ok, true, 'set ok');
    t.equal(env.items.length, 1, 'one row, not two');
});

t.run("ids and selector together are rejected", function () {
    var d = crudTree();
    var id = d.exec('/interface', 'print').items[0].id;
    var env = d.exec('/interface', 'set', { ids: [id], selector: '0', params: { mtu: '1400' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /not both/, 'ambiguity message');
});

t.run("ids must be an array", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'remove', { ids: 1 });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /array/, 'shape message');
});

t.run("empty ids matches nothing", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'remove', { ids: [] });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /no items match/, 'empty message');
});

t.run("live backend declares caps (a projection hint)", function () {
    var ro = cli.live(function () { return []; });
    t.equal(ro.caps.add, false, 'no add');
    t.equal(ro.caps.remove, false, 'no remove');
    t.equal(ro.caps.update, false, 'no update without opts.update');
    var rw = cli.live(function () { return []; }, { update: function () { return {}; } });
    t.equal(rw.caps.update, true, 'update with opts.update');
    t.equal(cli.array([]).caps, undefined, 'array: no caps = everything supported');
});

t.run("id-less rows are unnameable, not named \"undefined\"", function () {
    // A liveBackend whose rows lack the key field yields rows with no id.
    // String(id-less) is "undefined", so an ids entry of undefined or the
    // literal "undefined" must NOT target the first such row (a silent
    // wrong-row remove) — it is an honest miss.
    var rows = [{ name: 'x' }, { name: 'y' }];
    var d = cli.tree({
        thing: cli.resource({
            schema: { name: 'string' },
            backend: cli.live(function () { return rows; })
        })
    });
    var env = d.exec('/thing', 'remove', { ids: [undefined] });
    t.equal(env.ok, false, 'undefined entry rejected');
    t.match(env.errors[0].msg, /no longer exists/, 'an honest miss, not the read-only throw');
    t.equal(d.exec('/thing', 'print').items.length, 2, 'nothing removed');
    env = d.exec('/thing', 'remove', { ids: ['undefined'] });
    t.equal(env.ok, false, 'literal "undefined" rejected');
    t.equal(d.exec('/thing', 'print').items.length, 2, 'still nothing removed');
});

t.run("typed verb params: schema-shaped params validate + coerce + default", function () {
    var seen = null;
    var d = cli.tree({
        box: cli.singleton({
            schema: { hostname: 'string' },
            backend: cli.array([{ hostname: 'h' }]),
            verbs: [
                cli.verb('reboot', function (n, opts) { seen = opts.params; return 'in ' + opts.params.delay; },
                         { delay: { type: 'int', min: 0, max: 60, default: 5 },
                           mode: { type: 'enum', values: ['soft', 'hard'], required: true } },
                         'restart the box'),
                cli.verb('free', function (n, opts) { return (opts.args || []).join(' '); }, [])
            ]
        })
    });
    var env = d.exec('/box', 'reboot', { params: { delay: '99' } });
    t.equal(env.ok, false, 'bad params rejected before run');
    t.equal(seen, null, 'run never called');
    var fields = env.errors.map(function (e) { return e.field; }).sort().join(',');
    t.equal(fields, 'delay,mode', 'every field error reported, field-tagged');
    env = d.exec('/box', 'reboot', { params: { mode: 'soft' } });
    t.equal(env.ok, true, 'valid call runs');
    t.equal(env.text, 'in 5', 'default applied');
    env = d.exec('/box', 'reboot', { params: { mode: 'hard', delay: '7' } });
    t.equal(seen.delay, 7, 'coerced to int');
    // The line grammar gets the same validation (one model path).
    env = d.dispatch('/box reboot mode=warm');
    t.match(env, /not in/, 'typed line rejected with the enum error');
    // A free-form verb is unchanged: args through, nothing validated.
    t.equal(d.exec('/box', 'free', { args: ['a', 'b=c'] }).text, 'a b=c', 'free-form verb untouched');
    var nodeV = d.node('/box').customVerbs;
    t.ok(nodeV[0].schema && nodeV[0].schema.length === 2, 'typed verb exposes a normalized schema');
    t.equal(nodeV[1].schema, null, 'free-form verb has no schema');
});

// ---- CRUD rung C: find + grammar wiring (dispatch) ----------------------

t.run("find filters and sets indices for later set", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'w1', type: 'wireless' } });
    d.exec('/interface', 'add', { params: { name: 'w2', type: 'wireless' } });
    var f = d.exec('/interface', 'find', { where: { type: 'wireless' } });
    t.equal(f.ok, true, 'find ok');
    t.equal(f.items.length, 2, 'two wireless');
    // lastPrintOrder is now the find result — index 0 hits the first wireless
    var s = d.exec('/interface', 'set', { selector: '0', params: { running: 'yes' } });
    t.equal(s.ok, true, 'set by find-index works');
});

t.run("dispatch add", function () {
    var d = crudTree();
    var out = d.dispatch('/interface add name=eth9 type=ethernet');
    t.match(out, /eth9/, 'add renders new item');
    t.match(d.dispatch('/interface print'), /eth9/, 'appears in print');
});

t.run("dispatch set by name", function () {
    var d = crudTree();
    var out = d.dispatch('/interface set eth0 mtu=1400');
    t.match(out, /1400/, 'set renders updated value');
});

t.run("dispatch set by index after print", function () {
    var d = crudTree();
    d.dispatch('/interface print');
    var out = d.dispatch('/interface set 0 mtu=1400');
    t.match(out, /1400/, 'set by index works via dispatch');
});

t.run("dispatch remove", function () {
    var d = crudTree();
    var out = d.dispatch('/interface remove eth0');
    t.match(out, /eth0/, 'remove renders removed item');
    t.ok(!/eth0/.test(d.dispatch('/interface print')), 'eth0 gone after remove');
});

t.run("dispatch find", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'w1', type: 'wireless' } });
    var out = d.dispatch('/interface find type=ethernet');
    t.match(out, /eth0/, 'find shows ethernet only');
    t.ok(!/w1/.test(out), 'wireless excluded');
});

t.run("dispatch add error renders failure", function () {
    var d = crudTree();
    var out = d.dispatch('/interface add type=bogus');
    t.match(out, /failure/, 'failure rendered');
    t.match(out, /not in/, 'enum error surfaced');
});

t.run("complete lists CRUD verbs at resource", function () {
    var d = crudTree();
    var r = d.complete('/interface ', 11);
    t.ok(r.candidates.indexOf('add') >= 0, 'add');
    t.ok(r.candidates.indexOf('set') >= 0, 'set');
    t.ok(r.candidates.indexOf('remove') >= 0, 'remove');
    t.ok(r.candidates.indexOf('find') >= 0, 'find');
});

t.run("help for CRUD verbs", function () {
    var d = crudTree();
    t.match(d.help('/interface add'), /add — create/, 'add help');
    t.match(d.help('/interface set'), /set — update/, 'set help');
    t.match(d.help('/interface remove'), /remove — delete/, 'remove help');
    t.match(d.help('/interface find'), /find — list/, 'find help');
});

// ---- CRUD rung D: hardening ---------------------------------------------

t.run("add rejects id (opaque backend field, not a schema field)", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'add', { params: { name: 'x', id: '5' } });
    t.equal(env.ok, false, 'rejected');
    t.match(env.errors[0].msg, /unknown field/, 'id is unknown');
});

t.run("find with no matches is ok + empty (not an error)", function () {
    var d = crudTree();
    var env = d.exec('/interface', 'find', { where: { type: 'nonexistent' } });
    t.equal(env.ok, true, 'ok');
    t.deepEqual(env.items, [], 'empty, not error');
});

t.run("add then remove round-trips", function () {
    var d = crudTree();
    d.exec('/interface', 'add', { params: { name: 'tmp', type: 'ethernet' } });
    t.equal(d.exec('/interface', 'print').items.length, 2, 'added');
    d.exec('/interface', 'remove', { selector: 'tmp' });
    t.equal(d.exec('/interface', 'print').items.length, 1, 'removed');
});

// ---- `js` verb rung (REPL interop — design #6, sequencing step 4) -------
// `js` evaluates JavaScript over the global `repl` (same engine), so qorejs
// globals and anything a prior line created are visible. Available at every
// level; bare `js` enters a modal JS mode (.exit returns).

t.run("js one-shot eval returns display string", function () {
    var d = navTree();
    t.equal(d.dispatch('js 1+1'), '2', 'eval result rendered');
});

t.run("js one-shot preserves internal spacing", function () {
    var d = navTree();
    t.equal(d.dispatch('js 1 +  2'), '3', 'spaces inside payload kept');
});

t.run("js one-shot syntax error returns text (no throw)", function () {
    var d = navTree();
    var out = d.dispatch('js 1 +');
    t.match(out, /SyntaxError/, 'error surfaced as text');
});

t.run("js does not change cwd", function () {
    var d = navTree();
    d.dispatch('/system');
    d.dispatch('js 1+1');
    t.equal(d.prompt(), '[cli] /system> ', 'cwd unchanged by js');
});

t.run("bare js enters modal mode (prompt)", function () {
    var d = navTree();
    d.dispatch('/interface');
    var out = d.dispatch('js');
    t.match(out, /JS mode/, 'entry banner');
    t.equal(d.prompt(), '[js] /interface> ', 'prompt reflects js mode + path');
});

t.run("modal js evals a line", function () {
    var d = navTree();
    d.dispatch('js');
    t.equal(d.dispatch('1+1'), '2', 'line evals in js mode');
});

t.run("modal js .exit returns to cli", function () {
    var d = navTree();
    d.dispatch('js');
    var out = d.dispatch('.exit');
    t.match(out, /Left JS mode/, 'exit banner');
    t.equal(d.prompt(), '[cli] /> ', 'prompt back to cli');
    t.match(d.dispatch('print'), /interface/, 'cli verb works again');
});

t.run("modal js multi-line block via isComplete", function () {
    var d = navTree();
    d.dispatch('js');
    t.equal(d.dispatch('(function(){'), '', 'open brace continues');
    t.equal(d.prompt(), '... ', 'continuation prompt');
    t.equal(d.dispatch('return 7;'), '', 'still open');
    t.equal(d.dispatch('})()'), '7', 'closed block evals');
    t.equal(d.prompt(), '[js] /> ', 'back to js prompt');
});

t.run("modal js state persists across lines", function () {
    var d = navTree();
    d.dispatch('js');
    d.dispatch('__cli_js_probe = 41');
    t.equal(d.dispatch('__cli_js_probe + 1'), '42', 'prior assignment visible');
    d.dispatch('.exit');
});

t.run("js completes at first-token position, not path-prefixed", function () {
    var d = navTree();
    t.deepEqual(d.complete('j', 1).candidates, ['js'], 'js completable at root (first token)');
    // js is a GLOBAL command (runs in the shared engine, not scoped to a path),
    // valid only as the first token — so it is NOT offered after a path prefix
    // (`interface js` would be rejected by dispatch).
    t.deepEqual(d.complete('/interface j', 12).candidates, [],
        'js NOT offered after a path prefix');
    // It IS available at every level, though: cd into the resource, then `j`
    // completes to js at the new cwd (first-token position again).
    d.dispatch('/interface');
    t.deepEqual(d.complete('j', 1).candidates, ['js'],
        'js completable from within the resource cwd');
});

t.run("one-shot `js <expr>` completion delegates to repl", function () {
    var d = navTree();
    // Past the `js ` token the line is JavaScript, so completion delegates to
    // repl.complete (same as modal js mode) with offsets shifted past the prefix.
    var r = d.complete('js co', 5);
    t.ok(r.candidates.indexOf('console') >= 0, 'js co -> console (global scope)');
    t.equal(r.start, 3, 'start shifted past the "js " prefix');
    // Cursor still inside the `js` token completes the VERB, not JS globals.
    var v = d.complete('j', 1);
    t.deepEqual(v.candidates, ['js'], 'cursor in verb position offers js, not globals');
});

t.run("help for js verb", function () {
    var d = navTree();
    t.match(d.help('/interface js'), /JavaScript/, 'js help mentions JavaScript');
    t.match(d.help('/interface js'), /\.exit/, 'js help mentions .exit');
});

t.run("modal js complete delegates to repl", function () {
    var d = navTree();
    d.dispatch('js');
    var r = d.complete('cons', 4);
    t.ok(r.candidates.indexOf('console') >= 0, 'repl.complete drove in js mode');
    d.dispatch('.exit');
});

// ---- `js` verb hardening + synergy rung (design #6) ---------------------

t.run("js prefix is exact (jsfoo is not js)", function () {
    var d = navTree();
    var out = d.dispatch('jsfoo 1');
    t.match(out, /failure/, 'not treated as js');
    t.match(out, /unknown verb/, 'fell through to grammar');
});

t.run("js one-shot tolerates leading whitespace", function () {
    var d = navTree();
    t.equal(d.dispatch('   js 2+2'), '4', 'leading spaces skipped');
});

t.run("js one-shot tab separator", function () {
    var d = navTree();
    t.equal(d.dispatch('js\t3+3'), '6', 'tab after js is a separator');
});

t.run("ws-only js enters modal mode", function () {
    var d = navTree();
    var out = d.dispatch('js   ');
    t.match(out, /JS mode/, 'trailing ws treated as bare js');
    t.equal(d.prompt(), '[js] /> ', 'modal prompt');
    d.dispatch('.exit');
});

t.run(".exit at cli prompt is an unknown verb", function () {
    var d = navTree();
    var out = d.dispatch('.exit');
    t.match(out, /failure/, 'not a silent no-op');
    t.match(out, /unknown verb/, '.exit meaningful only in js mode');
});

t.run("js mode is pure JS (no CLI navigation)", function () {
    var d = navTree();
    d.dispatch('/interface');
    d.dispatch('js');
    var out = d.dispatch('..');                   // would navigate in cli mode
    t.match(out, /SyntaxError/, '.. evals as JS, not nav');
    t.equal(d.prompt(), '[js] /interface> ', 'cwd unchanged inside js mode');
    d.dispatch('.exit');
});

t.run("modal js bracket multi-line", function () {
    var d = navTree();
    d.dispatch('js');
    t.equal(d.dispatch('[1,2,'), '', 'open bracket continues');
    t.equal(d.prompt(), '... ', 'continuation prompt');
    t.equal(d.dispatch('3]'), '1,2,3', 'closed bracket evals');
    d.dispatch('.exit');
});

t.run("modal js paren multi-line", function () {
    var d = navTree();
    d.dispatch('js');
    t.equal(d.dispatch('(1+'), '', 'open paren continues');
    t.equal(d.dispatch('2)'), '3', 'closed paren evals');
    d.dispatch('.exit');
});

t.run("modal js buffer clears after a syntax error", function () {
    var d = navTree();
    d.dispatch('js');
    t.match(d.dispatch('1 +'), /SyntaxError/, 'bad line surfaces error');
    t.equal(d.prompt(), '[js] /> ', 'no continuation — buffer cleared');
    t.equal(d.dispatch('1+1'), '2', 'next line unaffected');
    d.dispatch('.exit');
});

t.run("modal js mid-block .exit clears the buffer", function () {
    var d = navTree();
    d.dispatch('js');
    t.equal(d.dispatch('(function(){'), '', 'open block');
    t.equal(d.prompt(), '... ', 'mid-block continuation');
    t.match(d.dispatch('.exit'), /Left JS mode/, 'exit mid-block');
    t.equal(d.prompt(), '[cli] /> ', 'back to cli');
    d.dispatch('js');                             // re-enter
    t.equal(d.prompt(), '[js] /> ', 'fresh — no stale ... prompt');
    t.equal(d.dispatch('1+1'), '2', 'clean eval, no leftover buffer');
    d.dispatch('.exit');
});

t.run("js reads shared tree state (read synergy)", function () {
    // `tree` is this script's top-level var -> engine global (quirk #9), so the
    // js payload sees it. Read-only; the shared fixture still has 2 interfaces.
    var n = tree.dispatch('js tree.exec("/interface","print").items.length');
    t.equal(n, '2', 'js sees shared tree item count');
});

t.run("js mutation reaches CLI print (bidirectional synergy)", function () {
    // Expose a fresh tree on the global so js can mutate it without polluting
    // the shared `tree` fixture; clean up afterward.
    var g = (function () { return this; })();
    g.__cli_syn = cli.tree({
        x: cli.resource({ schema: { name: 'string' }, backend: cli.array([]) })
    });
    var jsOut = g.__cli_syn.dispatch('js __cli_syn.dispatch("/x add name=via-js")');
    t.match(jsOut, /via-js/, 'js-side dispatch rendered the add');
    t.match(g.__cli_syn.dispatch('/x print'), /via-js/, 'CLI print sees the js-added item');
    delete g.__cli_syn;
});

t.run("modal js recursive dispatch routes to CLI (reentrancy)", function () {
    // Distinct from the one-shot synergy test above: MODAL mode sets jsMode, so
    // a tree.dispatch() the JS calls mid-eval must reach the CLI, not be
    // re-swallowed as a js line (would parse the CLI command as JS -> SyntaxError).
    var g = (function () { return this; })();
    g.__cli_re = cli.tree({
        x: cli.resource({ schema: { name: 'string' }, backend: cli.array([]) })
    });
    g.__cli_re.dispatch('js');
    var out = g.__cli_re.dispatch('__cli_re.dispatch("/x add name=rek")');
    t.match(out, /rek/, 'recursive dispatch reached the CLI');
    g.__cli_re.dispatch('.exit');                  // leave js mode before a CLI print
    t.match(g.__cli_re.dispatch('/x print'), /rek/, 'item added via js-driven dispatch');
    delete g.__cli_re;
});

t.run("dispatch 'js ?' shows js help", function () {
    var d = navTree();
    t.match(d.dispatch('/interface js ?'), /JavaScript/, 'js help via ? path');
});

t.run("js completable at singleton (every level)", function () {
    var d = navTree();
    // Available at every level = reachable once cd'd there (first-token
    // position), not as a path-prefixed verb (`/system/identity js` is invalid).
    d.dispatch('/system/identity');
    t.deepEqual(d.complete('j', 1).candidates, ['js'], 'js offered at a singleton cwd');
    t.deepEqual(d.complete('/system/identity j', 18).candidates, [],
        'js NOT offered path-prefixed at a singleton');
});

// ---- Custom verbs (cli.verb) ---------------------------------------------

function customTree() {
    return cli.tree({
        sys: cli.resource({
            schema: { name: 'string' },
            backend: cli.array([{ name: 'a' }]),
            verbs: [
                cli.verb('reboot', function () { return { ok: true, text: 'rebooting' }; }),
                cli.verb('echo', function (node, opts) { return 'msg=' + (opts.params ? opts.params.msg : ''); })
            ]
        })
    });
}

t.run("custom verb dispatches (was 'unknown verb')", function () {
    var d = customTree();
    t.equal(d.dispatch('sys reboot'), 'rebooting', 'reboot handler ran');
});

t.run("custom verb bare-value return is wrapped as text", function () {
    var d = customTree();
    t.equal(d.dispatch('sys echo msg=hi'), 'msg=hi', 'string return rendered + args passed');
});

t.run("custom verb listed in completion AND runnable", function () {
    var d = customTree();
    var r = d.complete('sys re', 6);
    t.deepEqual(r.candidates, ['reboot', 'remove'], 'reboot offered');
    t.notEqual(d.dispatch('sys reboot'), "failure — unknown verb 'reboot'", 'and it runs');
});

t.run("custom verb throw -> failure envelope, no crash", function () {
    var d = cli.tree({
        sys: cli.resource({
            schema: { name: 'string' },
            verbs: [cli.verb('boom', function () { throw new Error('kaboom'); })]
        })
    });
    t.match(d.dispatch('sys boom'), /failure — kaboom/, 'thrown error rendered');
});

t.run("a singleton takes custom verbs too", function () {
    // A singleton has no rows to select, so a verb is the only way to express
    // an ACTION on it (a device node's reboot, a remote proxy's toggle) —
    // exactly where actions most often belong.
    var fired = 0;
    var d = cli.tree({
        device: cli.singleton({
            schema: { model: 'string' },
            backend: cli.array([{ model: 'CM4' }]),
            verbs: [cli.verb('toggle', function () { fired++; return 'toggled'; })]
        })
    });
    t.equal(d.dispatch('device toggle'), 'toggled', 'verb ran on a singleton');
    t.equal(fired, 1, 'handler called once');
    t.ok(d.complete('device tog', 9).candidates.indexOf('toggle') >= 0,
         'and it completes');
});

// ---- export: replayable command script (design #7) -----------------------

t.run("export resource emits add lines per item", function () {
    var d = cli.tree({
        interface: cli.resource({
            schema: { name: 'string', type: ['ethernet', 'wireless'], running: 'bool' },
            backend: cli.array([
                { name: 'eth0', type: 'ethernet', running: true },
                { name: 'wlan0', type: 'wireless', running: false }
            ])
        })
    });
    var out = d.dispatch('/interface export');
    t.equal(out,
        '/interface add name=eth0 type=ethernet running=true\n' +
        '/interface add name=wlan0 type=wireless running=false',
        'two add lines with absolute path + bool round-trip');
});

t.run("export omits backend id (schema fields only)", function () {
    var d = cli.tree({
        x: cli.resource({ schema: { name: 'string' }, backend: cli.array([{ name: 'a' }]) })
    });
    t.equal(d.dispatch('/x export'), '/x add name=a', 'no id= leaks');
});

t.run("export round-trips through dispatch", function () {
    var src = cli.tree({
        x: cli.resource({ schema: { name: 'string', n: 'int' },
                          backend: cli.array([{ name: 'a', n: 1 }, { name: 'b', n: 2 }]) })
    });
    var script = src.dispatch('/x export');
    var dst = cli.tree({ x: cli.resource({ schema: { name: 'string', n: 'int' } }) });
    var lines = script.split('\n');
    for (var i = 0; i < lines.length; i++) dst.dispatch(lines[i]);
    var reexport = dst.dispatch('/x export');
    t.equal(reexport, script, 'replayed script re-exports identically');
});

t.run("export container recurses into descendants", function () {
    var d = cli.tree({
        ip: {
            addr: cli.resource({ schema: { name: 'string' }, backend: cli.array([{ name: 'lo' }]) }),
            route: cli.resource({ schema: { dst: 'string' }, backend: cli.array([{ dst: '0.0.0.0' }]) })
        }
    });
    var out = d.dispatch('/ip export');
    t.match(out, /\/ip\/addr add name=lo/, 'nested resource path emitted');
    t.match(out, /\/ip\/route add dst=0\.0\.0\.0/, 'sibling nested resource emitted');
});

// Review finding R13-2: what came after a line break was a command for `import`, and `js`
// runs JavaScript.
t.run("export: a value with a line break is no command", function () {
    function make() {
        return cli.tree({
            r: cli.resource({ schema: { name: "string", n: "int" } }),
            s: cli.singleton({ schema: { note: "string", n: "int" } })
        });
    }
    var tr = make(), bad = "x\njs Sys.setenv('QOREJS_CLI_TEST', 'ran')//";
    Sys.unsetenv("QOREJS_CLI_TEST");
    tr.exec("/r", "add", { params: { name: bad, n: 1 } });
    tr.exec("/r", "add", { params: { name: "x\r/r add name=y", n: 2 } });
    tr.exec("/s", "set", { params: { note: bad, n: 3 } });
    var script = tr.dispatch("export");
    script.split("\n").forEach(function (line) {
        t.ok(/^\/(r add|s set) /.test(line), "a line of its own: " + line);
    });
    var copy = make();
    t.equal(copy.replay(script).ok, true, "replays");
    t.equal(Sys.getenv("QOREJS_CLI_TEST", ""), "", "no JavaScript ran");
    ["/r", "/s"].forEach(function (p) { t.deepEqual(copy.exec(p, "print").items, tr.exec(p, "print").items, p + " as it was"); });
});

t.run("export empty resource yields empty string", function () {
    var d = cli.tree({ x: cli.resource({ schema: { name: 'string' } }) });
    t.equal(d.dispatch('/x export'), '', 'no items -> empty script');
});

t.run("export listed in verbs + help", function () {
    var d = cli.tree({ x: cli.resource({ schema: { name: 'string' } }) });
    t.match(d.dispatch('/x ?'), /export/, 'export shown in node help');
    t.match(d.dispatch('/x export ?'), /replayable/, 'export verb help');
});

// ---- cli.container: custom verbs on a container node ----------------------

function containerTree() {
    return cli.tree(cli.container({
        children: {
            settings: cli.singleton({
                schema: { host: 'string' },
                backend: cli.array([{ host: 'localhost' }])
            }),
            iface: cli.resource({
                schema: { name: 'string' },
                backend: cli.array([{ name: 'eth0' }])
            })
        },
        verbs: [
            cli.verb('ping', function (node, opts) {
                return 'pong' + (opts.params ? ' to=' + opts.params.to : '');
            }, [], 'ping — reach the thing\n  ping [to=<host>]')
        ]
    }));
}

t.run("cli.container keeps children AND takes custom verbs", function () {
    // Without this the ROOT of a verb-bearing tool would have to be a singleton,
    // which forfeits sub-nodes entirely.
    var d = containerTree();
    t.equal(d.root.kind, 'container', 'still a container');
    t.ok(d.node('/settings') !== null, 'child singleton built');
    t.ok(d.node('/iface') !== null, 'child resource built');
    t.equal(d.dispatch('ping'), 'pong', 'the container verb ran');
    t.equal(d.dispatch('ping to=dev'), 'pong to=dev', 'params reach the handler');
    t.match(d.dispatch('/settings print'), /localhost/, 'children still work');
});

t.run("a container verb is listed and completes", function () {
    var d = containerTree();
    t.match(d.dispatch('?'), /ping/, 'listed in node help');
    t.ok(d.complete('pi', 2).candidates.indexOf('ping') >= 0, 'and completes');
});

t.run("a plain-object container is unchanged", function () {
    var d = cli.tree({ a: { b: cli.singleton({ schema: { x: 'string' } }) } });
    t.equal(d.node('/a').kind, 'container', 'bare object is still a container');
    t.ok(d.node('/a/b') !== null, 'nested child built');
});

// ---- cli.verb help text ---------------------------------------------------

t.run("custom verb help comes from the declaration", function () {
    var d = containerTree();
    t.match(d.dispatch('ping ?'), /reach the thing/, 'declared help surfaced');
    t.match(d.dispatch('nope ?'), /no help for 'nope'/, 'unknown verb unchanged');
});

t.run("a custom verb with no help still says so", function () {
    var d = cli.tree({
        sys: cli.singleton({
            schema: { x: 'string' },
            verbs: [cli.verb('go', function () { return 'went'; })]
        })
    });
    t.match(d.dispatch('sys go ?'), /no help for 'go'/, 'no help declared');
});

// ---- dispatchOk: the typed form a one-shot host derives an exit code from --

t.run("dispatchOk carries the success bit, not just text", function () {
    var d = containerTree();
    t.equal(d.dispatchOk('ping').ok, true, 'success');
    t.equal(d.dispatchOk('ping').text, 'pong', 'and the rendered text');
    t.equal(d.dispatchOk('/nope print').ok, false, 'a bad path fails');
    t.equal(d.dispatchOk('/iface nosuchverb').ok, false, 'a bad verb fails');
});

t.run("required + readOnly schema field throws at tree-build", function () {
    t.throws(function () {
        cli.tree({ x: cli.resource({ schema: { serial: { type: 'string', required: true, readOnly: true } } }) });
    }, 'contradictory field rejected');
});

// ---- openModal: a verb asking the front-end for a fullscreen modal --------

// ---- review slice 13 ------------------------------------------------------

function fails(tr, line, re) {
    var r = tr.dispatchOk(line);
    t.equal(r.ok, false, line);
    t.match(r.text, re, line);
}
function small() {
    return cli.tree({
        r: cli.resource({
            schema: { name: "string", n: "int", up: "bool", f: "float", kind: { type: "enum", values: ["a", "b"] } },
            backend: cli.array([{ name: "one", n: 1, up: true }, { name: "two", n: 2, up: false }])
        }),
        s: cli.singleton({ schema: { note: "string" } }),
        ip: { firewall: cli.resource({ schema: { name: "string" } }) },
        firefly: {}
    });
}
function names(tr) { return tr.exec("/r", "print").items.map(function (i) { return i.name; }); }

t.run("a number is the whole text (R13-4)", function () {
    var tr = small();
    ["12abc", "0x10", "1.9", "1e3", "", "9007199254740993"].forEach(function (v) { fails(tr, "/r add name=x n=" + v, /int/); });
    ["1.5kg", "Infinity", "NaN", ".", "1,5"].forEach(function (v) { fails(tr, "/r add name=x f=" + v, /not a number/); });
    t.deepEqual(names(tr), ["one", "two"], "nothing added");
    var row = tr.exec("/r", "add", { params: { name: "x", n: "-7", f: "1.5e-3" } }).items[0];
    t.deepEqual([row.n, row.f], [-7, 0.0015], "numbers");
    t.equal(tr.exec("/r", "add", { params: { name: "x", n: 1.5 } }).ok, false, "a number that is no int");
});

t.run("no word is dropped (R13-5)", function () {
    var tr = small();
    fails(tr, "/r add name=My Host", /unexpected 'Host'.*quotes/);
    fails(tr, "/r set one n 5", /unexpected 'n' '5'/);
    fails(tr, "/r set one n=5 n=6", /n — given twice/);
    fails(tr, "/r remove one two", /unexpected 'two'/);
    fails(tr, "/r find one", /unexpected 'one'/);
    fails(tr, "/r print wher name=one", /unexpected 'wher' 'name=one'/);
    fails(tr, "/r print where", /where needs/);
    fails(tr, "/r print where name", /unexpected 'name'/);
    fails(tr, "/s set note", /unexpected 'note'/);
    fails(tr, "/r export all", /unexpected 'all'/);
    fails(tr, "/r add __proto__=x", /unknown field/);
    t.equal(names(tr).join(), "one,two", "nothing changed");
    fails(tr, "/r js 1", /unknown verb 'js'/);
});

t.run("quotes", function () {
    var tr = small();
    function add(word) { return tr.dispatchOk("/r add " + word).ok ? names(tr).pop() : null; }
    t.equal(add('name="My Host"'), "My Host", "after the =");
    t.equal(add('"name=Your Host"'), "Your Host", "around the word");
    t.equal(add('name="a\\"b\\\\c\\n\\t\\u0041"'), 'a"b\\c\n\tA', "escapes");
    t.equal(add('name=5"'), '5"', "a quote further on is a character");
    t.equal(add('name=C:\\temp'), "C:\\temp", "a backslash without quotes too");
    t.equal(add('name=""'), "", "an empty text");
    t.equal(add('name=a="b'), 'a="b', "only the first =");
    fails(tr, '/r add name="open', /closing " is missing/);
    fails(tr, '/r add name="a"b', /blank is missing/);
    fails(tr, '/r add name="\\q"', /unknown escape/);
    t.equal(tr.dispatchOk('/r set "My Host" n=9').ok, true, "a selector in quotes");
    tr.dispatch("/r add name=42");
    tr.dispatch('/r add name="a,b"');
    t.equal(tr.dispatchOk('/r remove "42"').ok && tr.dispatchOk('/r remove "a,b"').ok, true, "a name of digits, one with a comma");
    t.equal(names(tr).indexOf("42") + names(tr).indexOf("a,b"), -2, "removed");
    t.equal(tr.dispatchOk('/r add name="?"').ok, true, "no question for help");
});

t.run("quote() makes a word of an argument", function () {
    var tr = small();
    ["My Host", "a\nb", '"x"', "plain", "a\\b", "", "\u2028 x", "x "].forEach(function (v) {
        t.equal(tr.dispatchOk("/r add " + cli.quote("name=" + v)).ok, true, JSON.stringify(v));
        t.equal(names(tr).pop(), v, JSON.stringify(v) + " comes back");
    });
    t.equal(cli.quote("print") + cli.quote("name=x"), "printname=x", "no quotes where none are needed");
});

t.run("where reads values like set does (R13-16)", function () {
    var tr = small();
    function found(where) { return tr.exec("/r", "print", { where: where }).items.map(function (i) { return i.name; }).join(); }
    t.equal([found({ up: "yes" }), found({ up: false }), found({ n: "02" }), found({ kind: "" })].join("|"), "one|two|two|one,two", "found");
    fails(tr, "/r print where nam=one", /unknown field 'nam'/);
    fails(tr, "/r find n=x", /not an int/);
    t.equal(tr.exec("/", "print", { where: { name: "ip" } }).items.length, 1, "a container too");
});

t.run("print detail (R13-22)", function () {
    t.equal(small().dispatch("/r print where name=two detail"),
            "0   name  two\n    n     2\n    up    false\n    f     \n    kind  ", "a line per field");
});

t.run("rows named like something every object has (R13-14)", function () {
    var tr = cli.tree({ r: cli.resource({ schema: { name: "string", n: "int" }, backend: cli.array([{ id: "constructor", name: "toString" }]) }), constructor: {} });
    t.equal(tr.dispatchOk("/r set toString n=1").ok, true, "by name");
    t.equal(tr.exec("/r", "set", { ids: ["constructor"], params: { n: 2 } }).items.length, 1, "by id");
    t.ok(tr.complete("", 0).candidates.indexOf("constructor") >= 0, "completion");
});

t.run("a range is checked before it is walked (R13-15)", function () {
    var tr = small();
    tr.dispatch("/r print");
    var r = tr.dispatchOk("/r remove 0-999999999");
    t.ok(!r.ok && r.text.length < 200, "one message: " + r.text.slice(0, 200));
    fails(tr, "/r remove 1-0", /no range/);
});

t.run("ids stay unique (R13-18)", function () {
    var tr = cli.tree({ r: cli.resource({ schema: { id: "int", name: "string" }, backend: cli.array([{ name: "a" }, { id: 1, name: "b" }]) }) });
    tr.dispatch("/r add id=3 name=c");
    tr.dispatch("/r add name=d");
    fails(tr, "/r add id=3 name=e", /exists already/);
    fails(tr, "/r set d id=1", /exists already/);
    var ids = tr.exec("/r", "print").items.map(function (i) { return i.id; });
    t.equal(ids.slice().sort().filter(function (v, i, a) { return v !== a[i - 1]; }).length, 4, "four ids: " + ids);
});

t.run("one row of several fails (R13-12)", function () {
    var b = cli.array([{ name: "a" }, { name: "b" }, { name: "c" }]), update = b.update;
    b.update = function (id, patch) { if (id === 2) throw new Error("busy"); return update(id, patch); };
    var tr = cli.tree({ r: cli.resource({ schema: { name: "string", n: "int" }, backend: b }) });
    tr.dispatch("/r print");
    fails(tr, "/r set 0-2 n=1", /busy \(row 2 of 3; 1 changed before it\)/);
});

t.run("nothing of a value steers the terminal (R13-10)", function () {
    var tr = small();
    tr.exec("/r", "add", { params: { name: "\x1b[2Jx\ny\u009b" } });
    ["/r print", "/r print detail"].forEach(function (line) {
        var out = tr.dispatch(line);
        t.ok(!/[\x00-\x09\x0b-\x1f\x7f-\x9f]/.test(out) && out.indexOf("?[2Jx?y?") >= 0, line);
    });
    t.equal(tr.dispatch("/r print").split("\n").length, 4, "a line per row");
});

t.run("columns count cells (R13-28)", function () {
    var tr = small();
    tr.dispatch("/r add name=日本語 n=3");
    var lines = tr.dispatch("/r print").split("\n");
    t.equal(lines[1].indexOf("1"), 8, "a narrow name");
    t.equal(lines[3].indexOf("3"), 5, "three wide ones: " + lines[3]);
});

t.run("paths with a slash (R13-23)", function () {
    var tr = small();
    t.equal(tr.dispatchOk("ip/firewall print").ok, true, "relative");
    t.equal(tr.dispatchOk("/ip/firewall/print").ok, true, "with the verb");
    tr.dispatch("ip/firewall");
    t.equal(tr.prompt(), "[cli] /ip/firewall> ", "cd");
    tr.dispatch("../../r");
    t.equal(tr.prompt(), "[cli] /r> ", "up and down");
    fails(tr, "../ip/nope print", /no such path/);
    fails(tr, "/ip/firewall/js", /no such path/);
    tr.dispatch("/");
    t.deepEqual(tr.complete("ip/fi", 5).candidates, ["firewall"], "completion in there");
    t.deepEqual(tr.complete("nope/fi", 7).candidates, [], "none of the root");
});

t.run("help knows the node (R13-22)", function () {
    var tr = cli.tree({ s: cli.singleton({ schema: { x: "int" }, verbs: [
        cli.verb("restart", function () {}, { service: { type: "enum", values: ["a", "b"], required: true }, delay: { type: "int", min: 0, max: 60, default: 0 } }, "restart a service"),
        cli.verb("print", function () { return "mine"; }, [], "print of the node")
    ] }) });
    t.ok(tr.dispatch("/s set ?").indexOf("selector") === -1, "no selector at a singleton");
    t.match(tr.dispatch("/s restart ?"), /restart a service\n  restart service=<a\|b> \[delay=<0\.\.60>\]/, "typed verb");
    t.equal(tr.dispatch("/s print ?") + "|" + tr.dispatch("/s print"), "print of the node|mine", "its own print");
    t.equal(tr.dispatch("/s ?").match(/print/g).length, 1, "listed once");
    fails(tr, "/s restart service=a 5", /unexpected '5'/);
});

t.run("a wrong declaration throws when the tree is built (R13-24)", function () {
    function verbs(names) { return cli.container({ children: { kid: {} }, verbs: names.map(function (n) { return cli.verb(n, function () {}); }) }); }
    ["import", "js", "kid", "a b", "a/b", "?", ""].forEach(function (n) { t.throws(function () { cli.tree(verbs([n])); }, "verb " + n); });
    t.throws(function () { cli.tree(verbs(["x", "x"])); }, "twice");
    [{ type: "int", default: "x" }, { type: "enum", values: ["a"], default: "b" }, { type: "int", min: 5, default: 1 }, "constructor"].forEach(function (f) {
        t.throws(function () { cli.tree({ r: cli.resource({ schema: { f: f } }) }); }, JSON.stringify(f));
    });
    t.equal(cli.tree({ r: cli.resource({ schema: { f: { type: "int", default: "5" } } }) }).exec("/r", "add").items[0].f, 5, "read like a value");
});

t.run("unsubscribe while a change is reported (R13-26)", function () {
    var push = null, stopped = 0, got = [];
    var b = Object.assign(cli.array([{}]), { onChanged: function (cb) { push = cb; return function () { stopped++; }; } });
    var tr = cli.tree({ s: cli.singleton({ schema: { x: "int" }, backend: b }) });
    var one = tr.subscribe("/s", function () { got.push(1); one(); });
    var two = tr.subscribe("/s", function () { got.push(2); });
    push();
    t.equal(got.join(), "1,2", "the next one is told");
    t.equal(stopped, 0, "still one there");
    two(); two();
    t.equal(stopped, 1, "the backend is let go");
    tr.subscribe("/s", function () { got.push(3); });
    push();
    t.equal(got.join(), "1,2,3", "and asked again");
});

t.run("args() for the field of a free-form verb", function () {
    var a = small().args('kernel "a b" x="1 2"');
    t.deepEqual([a.args, a.rawArgs, a.params], [["kernel", "a b", "x=1 2"], ["kernel", '"a b"', 'x="1 2"'], { x: "1 2" }], "words");
    t.match(small().args('"a').errors[0].msg, /missing/, "a quote left open");
});

t.run("openModal reaches the registered front-end handler", function () {
    var d = containerTree();
    t.equal(d.modalSupported(), false, 'no handler registered yet');
    var seen = null;
    d.setModalHandler(function (url, props, settle, fail) {
        seen = { url: url, props: props, settle: settle, fail: fail };
    });
    t.equal(d.modalSupported(), true, 'handler registered');
    // The Promise executor runs synchronously, so the handler is called before
    // openModal returns — which is what lets a synchronous verb request one.
    var p = d.openModal('file:///tmp/x.qml', { a: 1 });
    t.equal(seen.url, 'file:///tmp/x.qml', 'url forwarded');
    t.equal(seen.props.a, 1, 'props forwarded');
    t.ok(typeof p.then === 'function', 'openModal returns a Promise');
    t.ok(typeof seen.settle === 'function' && typeof seen.fail === 'function',
         'the handler gets both settlers');
    d.setModalHandler(null);
    t.equal(d.modalSupported(), false, 'handler cleared');
    // No handler: the promise rejects rather than throwing past the verb. The
    // rejection is asynchronous, so attach a sink and assert only that the call
    // returned normally (test.js is synchronous-only).
    var q = d.openModal('file:///tmp/x.qml');
    q.catch(function () {});
    t.ok(typeof q.then === 'function', 'a host with no modal support still returns a Promise');
});

t.summary();
