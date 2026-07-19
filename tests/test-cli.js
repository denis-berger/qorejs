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
    t.deepEqual(r.candidates, ['print'], 'only print at resource');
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

t.summary();
