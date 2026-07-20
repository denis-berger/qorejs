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
    t.deepEqual(r.candidates, ['add', 'find', 'print', 'remove', 'set'], 'CRUD verbs at resource');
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
    var r = d.complete('/system/i', 9);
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

t.summary();
