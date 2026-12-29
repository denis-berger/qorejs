// lib/cli.js — a command tree (nodes with fields, rows and verbs) in the way of the
// RouterOS shell. How to use it: docs/qorejs/15-cli.md, why it is like this:
// plans/018-hierarchical-cli.md. The front-ends rely on three layers:
//   1. Model    — tree, schemas, backends. A verb returns an envelope, never formatted text.
//   2. Grammar  — a line becomes a call of the model; completion and help.
//   3. Renderer — an envelope becomes text.
//
// V4 has no async/await, no object spread and no globalThis (quirks #2, #37, #32).

// ---------------------------------------------------------------------------
// Schemas
// ---------------------------------------------------------------------------

function has(object, key) { return Object.prototype.hasOwnProperty.call(object, key); }

var FIELD_TYPES = { string: 1, int: 1, float: 1, bool: 1, enum: 1 };

// One field, normalized:
//   'string'            -> { type: 'string' }
//   ['a','b']           -> { type: 'enum', values: ['a','b'] }
//   { type:'int', ... } -> the same; keys that nobody here knows are hints for a view
function normalizeField(name, spec) {
    var bag;
    if (typeof spec === 'string') {
        bag = { type: spec };
    } else if (Object.prototype.toString.call(spec) === '[object Array]') {
        bag = { type: 'enum', values: spec.slice() };
    } else if (spec !== null && typeof spec === 'object') {
        bag = Object.assign({}, spec);
    } else {
        throw new Error("cli: field '" + name + "' has invalid schema (got " + typeof spec + ")");
    }
    validateSchemaBag(name, bag);
    return bag;
}

function validateSchemaBag(name, bag) {
    if (!bag || typeof bag !== 'object') {
        throw new Error("cli: field '" + name + "' schema must be an object");
    }
    if (!has(FIELD_TYPES, bag.type)) {
        throw new Error("cli: field '" + name + "' has unknown type '" + bag.type + "'");
    }
    if (bag.type === 'enum') {
        if (!bag.values || !bag.values.length) {
            throw new Error("cli: enum field '" + name + "' needs a non-empty 'values' array");
        }
        bag.values = bag.values.slice();
    }
    if (bag.validate !== undefined && typeof bag.validate !== 'function') {
        throw new Error("cli: field '" + name + "' 'validate' must be a function");
    }
    if (bag.complete !== undefined && typeof bag.complete !== 'function') {
        throw new Error("cli: field '" + name + "' 'complete' must be a function");
    }
    if (bag.default !== undefined && bag.default !== null) {
        var d = checkValue(bag, bag.default);
        if (d.error) throw new Error("cli: default of field '" + name + "': " + d.error);
        bag.default = d.value;
    }
}

// An object of fields by name becomes an array [{ name, ... }, ...], which is the order of the
// columns.
function normalizeSchema(schemaDecl) {
    if (schemaDecl === null || typeof schemaDecl !== 'object') {
        throw new Error("cli: schema must be an object");
    }
    var out = [];
    var keys = Object.keys(schemaDecl);
    for (var i = 0; i < keys.length; i++) {
        var k = keys[i];
        var field = Object.assign({ name: k }, normalizeField(k, schemaDecl[k]));
        // `add` refuses a readOnly field and demands a required one, and `export` leaves out
        // the readOnly ones, so its line could not be read back.
        if (field.required && field.readOnly) {
            throw new Error("cli: field '" + k + "' cannot be both required and readOnly");
        }
        out.push(field);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Backends: list(), get(), add(), update(), remove(). They return copies. The `id` of a row is
// theirs: it is given back to them as it is. `where` is not their business.
// ---------------------------------------------------------------------------

// Rows in memory. A row without an `id` gets a number.
function arrayBackend(items) {
    var data = [];
    var nextId = 1;
    function indexOf(id) {
        for (var i = 0; i < data.length; i++) {
            if (String(data[i].id) === String(id)) return i;
        }
        return -1;
    }
    function append(props) {
        var it = Object.assign({}, props);
        if (it.id === undefined) {
            while (indexOf(nextId) >= 0) nextId++;
            it.id = nextId++;
        } else if (indexOf(it.id) >= 0) {
            throw new Error("id '" + it.id + "' exists already");
        }
        data.push(it);
        return it.id;
    }
    var init = (items && items.length !== undefined) ? items : [];
    // An automatic id must not be one that a later row brings.
    var given = {};
    for (var g = 0; g < init.length; g++) if (init[g].id !== undefined) given['.' + init[g].id] = true;
    for (var i = 0; i < init.length; i++) {
        while (given['.' + nextId]) nextId++;
        append(init[i]);
    }
    return {
        list: function () {
            var out = [];
            for (var i = 0; i < data.length; i++) out.push(Object.assign({}, data[i]));
            return out;
        },
        get: function (id) {
            var i = indexOf(id);
            return i >= 0 ? Object.assign({}, data[i]) : null;
        },
        add: append,
        update: function (id, patch) {
            var i = indexOf(id);
            if (i < 0) return null;
            if (patch.id !== undefined && indexOf(patch.id) >= 0 && indexOf(patch.id) !== i)
                throw new Error("id '" + patch.id + "' exists already");
            Object.assign(data[i], patch);
            return Object.assign({}, data[i]);
        },
        remove: function (id) {
            var i = indexOf(id);
            if (i < 0) return null;
            var removed = Object.assign({}, data[i]);
            data.splice(i, 1);
            return removed;
        }
    };
}

// One table of a QSqlDatabase. `id` is the value of the column opts.key (default 'id'),
// which hides a column that is really named `id`. With an INTEGER PRIMARY KEY an `add` may
// leave the key out; one that the schema has (a name) comes with the `add`, and a `set` may
// change it. A bool of the schema is read as one, where SQLite has 0 and 1.
//
// What comes from a line goes to the database only as a bound value. Table and column names
// are the declaration's; they are quoted, but a table with quotes, brackets or blanks in it is
// taken as the SQL it is.
//
// `qore:sql` is loaded with the first query: a CLI without a table does not need the plugin.
function sqlBackend(db, table, opts) {
    opts = opts || {};
    var key = opts.key || 'id';
    var boolCols = [];
    var _QSqlQuery;
    function newQuery() {
        if (!_QSqlQuery) _QSqlQuery = require('qore:sql').QSqlQuery;
        return new _QSqlQuery(db);
    }
    function fail(q) {
        var le = q.lastError();
        throw new Error(table + ': ' + (le && le.text ? le.text : 'sql error'));
    }
    function quoted(name) {
        var mark = /MYSQL|MARIADB/.test(db.driverName()) ? '`' : '"';
        return mark + name.split(mark).join(mark + mark) + mark;
    }
    function tableSql() { return /^[\w.]+$|["`\[(\s]/.test(table) ? table : quoted(table); }
    // Throws what the database says.
    function run(sql, values) {
        var q = newQuery();
        if (!q.prepare(sql)) fail(q);
        for (var i = 0; i < values.length; i++) q.bindValue(i, values[i]);
        if (!q.exec()) fail(q);
        return q;
    }
    function decorate(row) {
        if (!row) return row;
        for (var i = 0; i < boolCols.length; i++) {
            var v = row[boolCols[i]];
            if (v === null || v === undefined || typeof v === 'boolean') continue;
            var b = parseBool(v);
            if (b !== null) row[boolCols[i]] = b;
        }
        // SQLite takes a quoted name that is no column for a text.
        if (row[key] === undefined) throw new Error(table + ": no column '" + key + "'");
        row.id = row[key];
        return row;
    }
    function getRow(id) {
        var q = run('SELECT * FROM ' + tableSql() + ' WHERE ' + quoted(key) + ' = ?', [id]);
        var got = q.next() ? decorate(q.record()) : null;
        q.finish();
        return got;
    }
    return {
        bindSchema: function (schema) {
            boolCols = [];
            for (var i = 0; i < schema.length; i++)
                if (schema[i].type === 'bool') boolCols.push(schema[i].name);
        },
        list: function () {
            // Without an order the lines of an export could change places between two runs.
            var q = run('SELECT * FROM ' + tableSql() + ' ORDER BY ' + quoted(key), []);
            var out = [];
            while (q.next()) out.push(decorate(q.record()));
            q.finish();
            return out;
        },
        get: getRow,
        add: function (props) {
            var cols = Object.keys(props);
            if (!cols.length) throw new Error(table + ': add needs at least one field');
            var q = run('INSERT INTO ' + tableSql() + ' (' + cols.map(quoted).join(', ') + ') VALUES (' +
                        cols.map(function () { return '?'; }).join(', ') + ')',
                        cols.map(function (c) { return props[c]; }));
            var id = props[key] !== undefined ? props[key] : q.lastInsertId();
            q.finish();
            return id;
        },
        update: function (id, patch) {
            var cols = Object.keys(patch);
            if (!cols.length) return getRow(id);
            run('UPDATE ' + tableSql() + ' SET ' +
                cols.map(function (c) { return quoted(c) + ' = ?'; }).join(', ') +
                ' WHERE ' + quoted(key) + ' = ?',
                cols.map(function (c) { return patch[c]; }).concat([id])).finish();
            return getRow(patch[key] !== undefined ? patch[key] : id);
        },
        remove: function (id) {
            var existing = getRow(id);
            run('DELETE FROM ' + tableSql() + ' WHERE ' + quoted(key) + ' = ?', [id]).finish();
            return existing;
        },
        // Several rows are written all or not at all (writeRows). null when there is no
        // transaction to be had, also because the script has one open.
        begin: function () {
            if (!db.transaction()) return null;
            return {
                commit: function () {
                    if (db.commit()) return;
                    db.rollback();
                    throw new Error(table + ': the transaction failed');
                },
                rollback: function () { db.rollback(); }
            };
        }
    };
}

// A live view of the properties of one QObject: read anew by each print, written through by
// set. The fields come from repl.schemaOf(obj), unless the node has a schema.
function qobjectBackend(obj) {
    var ID = 'self';
    var declared = null;     // the fields of the node
    // {} for what is no Qt object.
    function reflect() {
        return ((typeof repl !== 'undefined' && repl.schemaOf) ? repl.schemaOf(obj) : null) || {};
    }
    function schema() {
        // Every object has an objectName; a node that wants it says so in its schema.
        var s = reflect();
        delete s.objectName;
        return s;
    }
    // What the object says about the fields the node has.
    function fieldsOfNode() {
        if (!declared) return schema();
        var all = reflect(), s = {};
        for (var i = 0; i < declared.length; i++)
            if (has(all, declared[i])) s[declared[i]] = all[declared[i]];
        return s;
    }
    // JavaScript sees the number of an enum property. schemaOf() has its names in `values` and
    // the numbers in the same order in `numbers`.
    function readEnum(field, v) {
        if (!field || field.type !== 'enum' || typeof v !== 'number' || !field.numbers) return v;
        var i = field.numbers.indexOf(v);
        return i >= 0 ? field.values[i] : v;
    }
    function writeEnum(field, v) {
        if (!field || field.type !== 'enum' || typeof v !== 'string' || !field.numbers) return v;
        var i = field.values.indexOf(v);
        return i >= 0 ? field.numbers[i] : v;
    }
    function snapshot() {
        var row = { id: ID };
        var s = fieldsOfNode();
        var fields = Object.keys(s);
        for (var i = 0; i < fields.length; i++) {
            var k = fields[i];
            try { row[k] = readEnum(s[k], obj[k]); } catch (e) { row[k] = undefined; }
        }
        return row;
    }
    return {
        schema: schema,
        bindSchema: function (fields) { declared = fields.map(function (f) { return f.name; }); },
        list: function () { return [snapshot()]; },
        get: function (id) { return snapshot(); },
        update: function (id, patch) {
            var s = fieldsOfNode();
            var keys = Object.keys(patch);
            for (var i = 0; i < keys.length; i++) {
                var k = keys[i];
                obj[k] = writeEnum(s[k], patch[k]);
            }
            return snapshot();
        },
        add: function () { throw new Error('qobject is a singleton — use set'); },
        remove: function () { throw new Error('qobject is a singleton — use set'); },
        // NOTIFY is emitted for every write, one by `set` too, so nothing else has to tell of a
        // change. Several properties may share one signal.
        onChanged: function (cb) {
            if (!cb) return function () {};
            var s = fieldsOfNode();
            var seen = Object.create(null);
            var conns = [];
            var keys = Object.keys(s);
            for (var i = 0; i < keys.length; i++) {
                var sigName = s[keys[i]].notify;
                if (!sigName || seen[sigName]) continue;
                seen[sigName] = true;
                var sig = obj[sigName];
                if (sig && typeof sig.connect === 'function') {
                    sig.connect(cb);
                    conns.push(sig);
                }
            }
            return function () {
                for (var j = 0; j < conns.length; j++) {
                    try { conns[j].disconnect(cb); } catch (e) { /* already gone */ }
                }
            };
        }
    };
}

// Rows that readFn() returns anew each time. `id` is the field opts.key (default 'name').
// Read-only, unless opts.update(id, patch) is there. opts.schema counts for a node without a
// schema of its own.
function liveBackend(readFn, opts) {
    opts = opts || {};
    var key = opts.key || 'name';
    function fresh() {
        var items = (typeof readFn === 'function') ? readFn() : [];
        if (!items || typeof items === 'string' || items.length === undefined)
            throw new Error('live backend: the read function returned no array');
        var out = [];
        for (var i = 0; i < items.length; i++) {
            var it = items[i];
            if (it === null || typeof it !== 'object') continue;
            // A copy: the rows may be the script's own.
            out.push(it.id === undefined && it[key] !== undefined ? Object.assign({}, it, { id: it[key] }) : it);
        }
        return out;
    }
    return {
        schema: opts.schema ? function () { return opts.schema; } : undefined,
        // For a view, which leaves out the controls of what is false here. No `caps`, or a key
        // that is missing, means that it can be done.
        caps: { add: false, remove: false, update: !!opts.update },
        list: fresh,
        get: function (id) {
            var items = fresh();
            for (var i = 0; i < items.length; i++) {
                if (String(items[i].id) === String(id)) return items[i];
            }
            return null;
        },
        update: opts.update || function () { throw new Error('live backend is read-only'); },
        add: function () { throw new Error('live backend: rows cannot be added'); },
        remove: function () { throw new Error('live backend: rows cannot be removed'); }
    };
}

// ---------------------------------------------------------------------------
// Nodes: resource(), container(), singleton() and verb() return markers, buildTree() makes
// the nodes of them. A plain object is a container without verbs.
// ---------------------------------------------------------------------------

function resource(spec) { return { __cli: 'resource', spec: spec || {} }; }
function singleton(spec) { return { __cli: 'singleton', spec: spec || {} }; }
function container(spec) { return { __cli: 'container', spec: spec || {} }; }
// `params`: an array (free-form, run() reads opts.args) or a schema: then opts.params is
// checked as in `add` before run() sees it, and a view can make a form of it.
function verb(name, run, params, help) {
    var typed = params !== null && typeof params === 'object' && !Array.isArray(params);
    return {
        __cli: 'verb', name: name, run: run,
        params: typed ? [] : (params || []),
        schema: typed ? normalizeSchema(params) : null,
        help: help || ''
    };
}

// The schema of the declaration, else the one of the backend.
function resolveSchema(declSchema, backend) {
    var src = declSchema;
    if (!src && backend && typeof backend.schema === 'function') src = backend.schema();
    return normalizeSchema(src || {});
}

function buildNode(name, def, parent) {
    var node = { kind: null, name: name, parent: parent, verbs: [], nameField: 'name' };

    if (def !== null && typeof def === 'object' && def.__cli === 'resource') {
        node.kind = 'resource';
        node.backend = def.spec.backend || arrayBackend([]);
        node.schema = resolveSchema(def.spec.schema, node.backend);
        if (typeof node.backend.bindSchema === 'function') node.backend.bindSchema(node.schema);
        node.nameField = def.spec.nameField || 'name';
        if (def.spec.verbs) node.customVerbs = def.spec.verbs.slice();
    } else if (def !== null && typeof def === 'object' && def.__cli === 'singleton') {
        node.kind = 'singleton';
        node.backend = def.spec.backend || arrayBackend([{}]);
        node.schema = resolveSchema(def.spec.schema, node.backend);
        if (typeof node.backend.bindSchema === 'function') node.backend.bindSchema(node.schema);
        node.nameField = def.spec.nameField || 'name';
        if (def.spec.verbs) node.customVerbs = def.spec.verbs.slice();
    } else if (def !== null && typeof def === 'object' && def.__cli === 'container') {
        node.kind = 'container';
        node.children = {};
        var ckeys = Object.keys(def.spec.children || {});
        for (var c = 0; c < ckeys.length; c++) {
            node.children[ckeys[c]] = buildNode(ckeys[c], def.spec.children[ckeys[c]], node);
        }
        if (def.spec.verbs) node.customVerbs = def.spec.verbs.slice();
    } else if (def !== null && typeof def === 'object') {
        node.kind = 'container';
        node.children = {};
        var keys = Object.keys(def);
        for (var i = 0; i < keys.length; i++) {
            var k = keys[i];
            node.children[k] = buildNode(k, def[k], node);
        }
    } else {
        throw new Error("cli: node '" + name + "' has an invalid definition");
    }
    checkVerbs(node);
    return node;
}

// A verb that no line can reach is a mistake in the declaration: a child of that name comes
// first, `js` and `import` belong to the grammar. A built-in name (`print`) is fine, the
// node's own verb is taken instead.
function checkVerbs(node) {
    var seen = Object.create(null);
    (node.customVerbs || []).forEach(function (v) {
        var why = !v || v.__cli !== 'verb' || typeof v.run !== 'function' ? 'is no cli.verb(name, run)'
                : !/^[^\s\/="?.#][^\s\/="?]*$/.test(String(v.name)) ? 'cannot be typed'
                : v.name === 'js' || v.name === 'import' ? 'is a command of the CLI itself'
                : childOf(node, v.name) ? 'has the name of a child node'
                : seen[v.name] ? 'is there twice' : '';
        if (why) throw new Error("cli: verb '" + (v && v.name) + "' of " + nodePath(node) + ' ' + why);
        seen[v.name] = true;
    });
}

function buildTree(rootDef) {
    return { root: buildNode('', rootDef, null) };
}

// ---------------------------------------------------------------------------
// Verbs. They return an envelope, { ok, items, schema } or { ok: false, errors }
// ---------------------------------------------------------------------------

function errEnvelope(field, msg) {
    var e = { msg: msg };
    if (field) e.field = field;
    return { ok: false, errors: [e] };
}

// run(node, opts, session) returns an envelope, or a text, or nothing. A verb that is not done
// yet returns a promise of one of these: the envelope then has `pending`, a promise of the
// envelope that is never rejected.
function execCustomVerb(node, verbName, opts, session) {
    var cv = customVerb(node, verbName);
    if (!cv) return null;
    if (cv.schema) {
        var params = Object.assign({}, opts.params || {});
        var errs = validateParams(cv.schema, params);
        if (errs.length) return { ok: false, errors: errs };
        opts = Object.assign({}, opts, { params: applyDefaults(cv.schema, params) });
    }
    var out;
    try { out = cv.run(node, opts, session); }
    catch (e) { return errEnvelope(null, messageOf(e)); }
    if (!out || typeof out.then !== 'function') return envelopeOf(out);
    return { ok: true, text: '', pending: out.then(envelopeOf, function (e) {
        return errEnvelope(null, messageOf(e));
    }) };
}

function envelopeOf(out) {
    if (out && typeof out === 'object' && typeof out.ok === 'boolean') return out;
    return { ok: true, text: out === undefined ? '' : String(out) };
}

function customVerb(node, name) {
    var verbs = (node && node.customVerbs) || [];
    for (var i = 0; i < verbs.length; i++) if (verbs[i].name === name) return verbs[i];
    return null;
}

function messageOf(e) { return (e && e.message) ? e.message : String(e); }

function execVerb(node, verbName, opts, session) {
    opts = opts || {};
    session = session || { lastPrintOrder: [] };
    if (!node) return errEnvelope(null, 'no such node');
    var custom = execCustomVerb(node, verbName, opts, session);
    if (custom) return custom;
    // For every kind: a container exports what is below it.
    if (verbName === 'export') return execExport(node);
    if (node.kind === 'container') {
        if (verbName === 'print') return execPrintContainer(node, opts);
        return errEnvelope(null, "unknown verb '" + verbName + "'");
    }
    if (node.kind === 'singleton') {
        if (verbName === 'print') return execPrint(node, opts);
        if (verbName === 'set') return execSetSingleton(node, opts);
        return errEnvelope(null, "singleton does not support '" + verbName + "' (print/set only)");
    }
    if (node.kind === 'resource') {
        if (verbName === 'print') return execPrint(node, opts);
        if (verbName === 'find') return execFind(node, opts);
        if (verbName === 'add') return execAdd(node, opts);
        if (verbName === 'set') return execSet(node, opts, session);
        if (verbName === 'remove') return execRemove(node, opts, session);
        return errEnvelope(null, "unknown verb '" + verbName + "'");
    }
    return errEnvelope(null, "cannot exec node kind '" + node.kind + "'");
}

// The rows whose fields have the values of `where`, as a print envelope. Those are read like
// the ones of `set`, so 'up=yes' finds a true. `field=` finds rows without a value.
function selectItems(items, where, schema, opts) {
    var errs = [], tests = [];
    Object.keys(where || {}).forEach(function (k) {
        var field = findField(schema, k) || (k === 'id' ? { name: k, type: 'string' } : null);
        if (!field) { errs.push({ field: k, msg: "unknown field '" + k + "'" }); return; }
        var c = where[k] === '' ? { value: '' } : coerceValue(field, where[k]);
        if (c.error) errs.push({ field: k, msg: c.error });
        else tests.push({ name: k, bool: typeof c.value === 'boolean', value: c.value });
    });
    if (errs.length) return { ok: false, errors: errs };
    var out = [];
    for (var i = 0; i < items.length; i++) {
        var item = items[i];
        if (tests.every(function (t) {
            var v = item[t.name];
            if (v === undefined || v === null) return t.value === '';
            return t.bool ? parseBool(v) === t.value : String(v) === String(t.value);
        })) out.push(item);
    }
    var env = { ok: true, items: out, schema: schema };
    if (opts.detail) env.detail = true;
    return env;
}

function execPrint(node, opts) {
    return selectItems(node.backend.list(), opts.where, node.schema, opts);
}

function execFind(node, opts) {
    return selectItems(node.backend.list(), opts.where, node.schema, opts);
}

function execPrintContainer(node, opts) {
    var items = [];
    var keys = Object.keys(node.children || {});
    for (var i = 0; i < keys.length; i++) items.push({ name: keys[i] });
    return selectItems(items, opts.where, [{ name: 'name', type: 'string' }], opts);
}

// ---------------------------------------------------------------------------
// add, set, remove: checked values, selected rows
// ---------------------------------------------------------------------------

function findField(schema, name) {
    for (var i = 0; i < schema.length; i++) {
        if (schema[i].name === name) return schema[i];
    }
    return null;
}

function parseBool(s) {
    s = String(s).toLowerCase();
    if (s === 'true' || s === 'yes' || s === '1' || s === 'on') return true;
    if (s === 'false' || s === 'no' || s === '0' || s === 'off') return false;
    return null;
}

// The value of a text in the type of the field: { value } or { error }. The whole text has to
// be a number: '12abc', '1.5' and '1e3' are no int.
function coerceValue(field, raw) {
    var t = field.type;
    var s = String(raw).trim();
    if (t === 'int') {
        if (!/^[+-]?\d+$/.test(s)) return { error: "'" + raw + "' is not an int" };
        if (!Number.isSafeInteger(Number(s))) return { error: "'" + raw + "' is too large for an int" };
        return { value: Number(s) };
    }
    if (t === 'float') {
        if (!/^[+-]?(\d+\.?\d*|\.\d+)(e[+-]?\d+)?$/i.test(s) || !isFinite(Number(s)))
            return { error: "'" + raw + "' is not a number" };
        return { value: Number(s) };
    }
    if (t === 'bool') {
        var b = parseBool(s);
        if (b === null) return { error: "'" + raw + "' is not a bool (true/false)" };
        return { value: b };
    }
    return { value: raw };    // an enum: checkValue() looks at its values
}

// A value of that field: of its type, one of its `values`, between `min` and `max`.
function checkValue(field, raw) {
    var c = coerceValue(field, raw);
    if (c.error) return c;
    if (field.type === 'enum' && field.values.indexOf(c.value) === -1)
        return { error: "'" + c.value + "' not in {" + field.values.join(', ') + '}' };
    if (field.type === 'int' || field.type === 'float') {
        if (field.min !== undefined && c.value < field.min) return { error: c.value + ' below min ' + field.min };
        if (field.max !== undefined && c.value > field.max) return { error: c.value + ' above max ' + field.max };
    }
    return c;
}

// Checks `params` and puts the values in their types into it. Returns all errors, not only
// the first. opts.update (set): a required field may be missing.
function validateParams(schema, params, opts) {
    opts = opts || {};
    var errs = [];
    var keys = Object.keys(params);
    for (var i = 0; i < keys.length; i++) {
        var k = keys[i];
        var field = findField(schema, k);
        if (!field) { errs.push({ field: k, msg: "unknown field '" + k + "'" }); continue; }
        if (field.readOnly) {
            errs.push({ field: k, msg: "field '" + k + "' is read-only" });
            continue;
        }
        var c = checkValue(field, params[k]);
        if (c.error) { errs.push({ field: k, msg: c.error }); continue; }
        params[k] = c.value;
        if (field.validate) {
            var v = field.validate(c.value);
            if (v !== true) errs.push({ field: k, msg: v || ("invalid value for '" + k + "'") });
        }
    }
    if (!opts.update) {
        for (var j = 0; j < schema.length; j++) {
            if (schema[j].required && params[schema[j].name] === undefined) {
                errs.push({ field: schema[j].name, msg: "field '" + schema[j].name + "' is required" });
            }
        }
    }
    return errs;
}

function applyDefaults(schema, params) {
    var out = Object.assign({}, params);
    for (var i = 0; i < schema.length; i++) {
        var f = schema[i];
        if (out[f.name] === undefined && f.default !== undefined) out[f.name] = f.default;
    }
    return out;
}

function execAdd(node, opts) {
    var params = Object.assign({}, opts.params || {});
    var errs = validateParams(node.schema, params);
    if (errs.length) return { ok: false, errors: errs };
    var full = applyDefaults(node.schema, params);
    var id = node.backend.add(full);
    var item = node.backend.get(id);
    return { ok: true, items: item ? [item] : [], schema: node.schema };
}

function isDigits(s) {
    if (!s.length) return false;
    for (var i = 0; i < s.length; i++) {
        var c = s.charAt(i);
        if (c < '0' || c > '9') return false;
    }
    return true;
}

// The rows of a selector: { items, errors }, each row once. '3', '0,2,5' and '2-5' count in
// `lastPrintOrder`, anything else is a name in `currentList`. `exact` (it was in quotes): the
// whole text is one name, '42' or 'a,b' too.
function resolveSelector(lastPrintOrder, currentList, selectorStr, nameField, exact) {
    var items = [];
    var errors = [];
    var seen = Object.create(null);
    function push(item) {
        var key = String(item.id);
        if (!seen[key]) { seen[key] = 1; items.push(item); }
    }
    var parts = exact ? [String(selectorStr)] : String(selectorStr || '').split(',');
    for (var p = 0; p < parts.length; p++) {
        var part = exact ? parts[p] : parts[p].trim();
        if (!part) continue;
        var dash = part.split('-');
        if (!exact && dash.length <= 2 && dash.every(isDigits)) {
            var lo = parseInt(dash[0], 10), hi = parseInt(dash[dash.length - 1], 10);
            if (!lastPrintOrder.length)
                errors.push({ msg: 'no prior print — print or find first (a name of digits: "' + part + '")' });
            else if (hi < lo)
                errors.push({ msg: "'" + part + "' is no range" });
            else if (hi >= lastPrintOrder.length)
                errors.push({ msg: 'index ' + hi + ' out of range' });
            else
                for (var idx = lo; idx <= hi; idx++) push(lastPrintOrder[idx]);
        } else {
            var matched = 0;
            for (var k = 0; k < currentList.length; k++) {
                if (String(currentList[k][nameField]) === part) { push(currentList[k]); matched++; }
            }
            if (!matched) errors.push({ msg: "no item named '" + part + "'" });
        }
    }
    return { items: items, errors: errors };
}

// The rows with these ids, in the form of resolveSelector(). For a view, which has rows on the
// screen: if the list has changed since, a number would mean another row, and a name may be
// there twice. A line cannot give ids. One that is missing is an error.
function resolveIds(currentList, ids) {
    var items = [];
    var errors = [];
    var seen = Object.create(null);
    if (!Array.isArray(ids)) return { items: items, errors: [{ msg: 'ids must be an array' }] };
    for (var i = 0; i < ids.length; i++) {
        var key = String(ids[i]);
        if (seen[key]) continue;
        seen[key] = 1;
        var hit = null;
        for (var k = 0; k < currentList.length; k++) {
            // String() would make a row without an id match ids: [undefined].
            if (currentList[k].id === undefined) continue;
            if (String(currentList[k].id) === key) { hit = currentList[k]; break; }
        }
        if (hit) items.push(hit);
        else errors.push({ msg: "row " + key + " no longer exists" });
    }
    return { items: items, errors: errors };
}

// The rows that opts.ids or opts.selector mean; both at once would be ambiguous.
function resolveTargets(node, opts, session) {
    if (opts.ids !== undefined) {
        if (opts.selector !== undefined && opts.selector !== '')
            return { items: [], errors: [{ msg: 'give ids or a selector, not both' }] };
        return resolveIds(node.backend.list(), opts.ids);
    }
    // A number counts in the last print of this node: the row of another node with that number
    // has an id too, which would name some row here.
    var order = session.lastPrintNode === node ? session.lastPrintOrder : [];
    return resolveSelector(order, node.backend.list(), opts.selector, node.nameField, opts.exact);
}

// Write each of the rows; the envelope has what `write` returned for them. When one fails,
// a backend with begin() takes the others back, and else the message says how many are done.
function writeRows(node, items, write) {
    var tx = items.length > 1 && typeof node.backend.begin === 'function' ? node.backend.begin() : null;
    var out = [];
    for (var i = 0; i < items.length; i++) {
        try {
            if (items[i].id === undefined) throw new Error('row has no id');
            var row = write(items[i].id);
            if (row) out.push(row);
        } catch (e) {
            if (tx) tx.rollback();
            return errEnvelope(null, messageOf(e) + (items.length === 1 ? ''
                : tx ? ' (no row changed)' : ' (row ' + (i + 1) + ' of ' + items.length + '; ' + i + ' changed before it)'));
        }
    }
    if (tx) tx.commit();
    return { ok: true, items: out, schema: node.schema };
}

function execSet(node, opts, session) {
    var sel = resolveTargets(node, opts, session);
    if (sel.errors.length) return { ok: false, errors: sel.errors };
    if (!sel.items.length) return { ok: false, errors: [{ msg: 'no items match selector' }] };
    var patch = Object.assign({}, opts.params || {});
    var errs = validateParams(node.schema, patch, { update: true });
    if (errs.length) return { ok: false, errors: errs };
    return writeRows(node, sel.items, function (id) { return node.backend.update(id, patch); });
}

// The node is one row: no selector.
function execSetSingleton(node, opts) {
    var items = node.backend.list();
    if (!items.length) return { ok: false, errors: [{ msg: 'singleton has no row to set' }] };
    var patch = Object.assign({}, opts.params || {});
    var errs = validateParams(node.schema, patch, { update: true });
    if (errs.length) return { ok: false, errors: errs };
    var u = node.backend.update(items[0].id, patch);
    return { ok: true, items: u ? [u] : [], schema: node.schema };
}

function execRemove(node, opts, session) {
    var sel = resolveTargets(node, opts, session);
    if (sel.errors.length) return { ok: false, errors: sel.errors };
    if (!sel.items.length) return { ok: false, errors: [{ msg: 'no items match selector' }] };
    return writeRows(node, sel.items, function (id) { return node.backend.remove(id); });
}

// ---------------------------------------------------------------------------
// export: the lines that make the rows again
// ---------------------------------------------------------------------------

// The path from the root, so an exported line does the same from anywhere.
function nodePath(node) {
    var names = [];
    for (var n = node; n && n.parent; n = n.parent) names.unshift(n.name);
    return '/' + names.join('/');
}

// A word as the grammar reads it back (splitWords): in quotes when it has blanks or
// control characters in it, or starts with a quote.
function quoteValue(v) {
    var text = String(v);
    if (!/[\s\x00-\x1f\x7f-\x9f]|^"/.test(text)) return text;
    return '"' + text.replace(/["\\]/g, '\\$&').replace(/[\x00-\x1f\x7f-\x9f\u2028\u2029]/g, function (c) {
        return { '\n': '\\n', '\r': '\\r', '\t': '\\t' }[c] || '\\u' + ('000' + c.charCodeAt(0).toString(16)).slice(-4);
    }) + '"';
}

// One argument of a command line as a word of a CLI line: `name=My Host` becomes
// name="My Host". For a script that hands its argv to dispatch().
function quoteWord(word) {
    var kv = splitKv(String(word));
    if (kv && !/[\s"]/.test(kv.k)) return kv.k + '=' + quoteValue(kv.v);
    return word === '' ? '""' : quoteValue(word);
}

// The words field=value of a row. Left out: fields without a value, those that `set` would
// refuse (readOnly), and what is not in the schema, like the `id` of an array backend.
function exportKvs(schema, item) {
    var parts = [];
    for (var i = 0; i < schema.length; i++) {
        var field = schema[i];
        if (field.readOnly) continue;
        var v = item[field.name];
        if (v === undefined || v === null) continue;
        parts.push(field.name + '=' + quoteValue(v));
    }
    return parts;
}

// `<path> add ...` for each row, `<path> set ...` for a singleton, for all nodes from here on.
function exportNode(node, lines) {
    if (node.kind === 'container') {
        var keys = Object.keys(node.children || {});
        for (var i = 0; i < keys.length; i++) exportNode(node.children[keys[i]], lines);
    } else if (node.kind === 'resource') {
        var path = nodePath(node);
        var items = node.backend.list();
        for (var j = 0; j < items.length; j++) {
            var kvs = exportKvs(node.schema, items[j]);
            lines.push(path + ' add' + (kvs.length ? ' ' + kvs.join(' ') : ''));
        }
    } else if (node.kind === 'singleton') {
        var spath = nodePath(node);
        var sitems = node.backend.list();
        if (sitems.length) {
            var skvs = exportKvs(node.schema, sitems[0]);
            if (skvs.length) lines.push(spath + ' set ' + skvs.join(' '));
        }
    }
}

function execExport(node) {
    var lines = [];
    exportNode(node, lines);
    return { ok: true, text: lines.join('\n') };
}

// ---------------------------------------------------------------------------
// Renderer: from an envelope to text, whatever the verb was
// ---------------------------------------------------------------------------

// A value as text for the terminal. It may come from the network: a control character in
// it must not move the cursor or break the line.
function renderValue(v) {
    if (v === undefined || v === null) return '';
    return String(v).replace(/[\x00-\x1f\x7f-\x9f]/g, '?');
}

// Cells that a text takes in a terminal: two for most of East Asia and emoji, none for what
// goes on top of the character before.
var cellMeter = null;
function cellWidth(text) {
    text = String(text);
    if (!/[^\x20-\x7e]/.test(text)) return text.length;
    if (!cellMeter) cellMeter = makeCellMeter();
    return cellMeter.width(text);
}

// The Tui module knows what a character takes; a second table here would only come to
// differ from it. Without that module: one cell for each, two for the common wide ones.
function makeCellMeter() {
    var comp = typeof Qt === 'undefined' ? null : Qt.createComponent(besideUrl('cli-width.qml'));
    var meter = comp && comp.status === 1 ? comp.createObject(null) : null;
    return meter || { width: function (text) {
        return Array.from(text).reduce(function (n, ch) {
            return n + (/[\u0300-\u036f\u200b-\u200f\ufe00-\ufe0f]/.test(ch) ? 0
                      : ch.length > 1 || /[\u1100-\u115f\u2e80-\ua4cf\uac00-\ud7a3\uf900-\ufaff\uff00-\uff60]/.test(ch) ? 2 : 1);
        }, 0);
    } };
}

// Color is off unless the host says setColor(true). InlineRegion.log() writes the text as it
// is, so these are escape sequences and no markup.
var ANSI = '\x1b[';
function sgr(code, s) { return ANSI + code + 'm' + s + ANSI + '0m'; }
function ansiBold(s)  { return sgr('1', s); }
function ansiRed(s)   { return sgr('31', s); }
function ansiGreen(s) { return sgr('32', s); }

function tintValue(field, plain, raw) {
    if (field && field.type === 'bool')
        return raw ? ansiGreen(plain) : ansiRed(plain);
    return plain;
}

function padRight(s, n) { return s + ' '.repeat(Math.max(0, n - cellWidth(s))); }

function columnWidths(schema, items) {
    var widths = [];
    for (var c = 0; c < schema.length; c++) widths[c] = cellWidth(schema[c].name);
    for (var i = 0; i < items.length; i++) {
        for (var c = 0; c < schema.length; c++) {
            var w = cellWidth(renderValue(items[i][schema[c].name]));
            if (w > widths[c]) widths[c] = w;
        }
    }
    return widths;
}

function renderTable(env, color) {
    var schema = env.schema || [];
    var items = env.items || [];
    if (!schema.length) return '(no schema)';
    var widths = columnWidths(schema, items);
    var lines = [];
    var header = '';
    for (var c = 0; c < schema.length; c++) {
        if (c) header += '  ';
        header += padRight(schema[c].name, widths[c]);
    }
    lines.push(color ? ansiBold(header) : header);
    for (var i = 0; i < items.length; i++) {
        var row = '';
        for (var c2 = 0; c2 < schema.length; c2++) {
            if (c2) row += '  ';
            var raw = items[i][schema[c2].name];
            var plain = renderValue(raw);
            // Padded by the width of the plain text: the sequences take no cells.
            var val = color ? tintValue(schema[c2], plain, raw) : plain;
            row += val + ' '.repeat(Math.max(0, widths[c2] - cellWidth(plain)));
        }
        lines.push(row);
    }
    return lines.join('\n');
}

// A line per field, the number of the row before the first (`set <number> ...`).
function renderDetail(env, color) {
    var schema = env.schema || [];
    var widths = 0;
    for (var c = 0; c < schema.length; c++) widths = Math.max(widths, cellWidth(schema[c].name));
    return (env.items || []).map(function (item, i) {
        return schema.map(function (field, f) {
            var plain = renderValue(item[field.name]);
            var name = padRight(field.name, widths);
            return padRight(f ? '' : String(i), 4) + (color ? ansiBold(name) : name) + '  ' +
                   (color ? tintValue(field, plain, item[field.name]) : plain);
        }).join('\n');
    }).join('\n\n');
}

function renderErrors(env, color) {
    var lines = [];
    ((env && env.errors) || []).forEach(function (e) {
        var line = 'failure' + (e.field ? ': ' + e.field : '') + ' — ' + e.msg;
        line = line.split('\n').map(renderValue).join('\n');
        lines.push(color ? ansiRed(line) : line);
    });
    if (env && env.text) lines.push(env.text);     // import: how many went well
    return lines.length ? lines.join('\n') : '(no output)';
}

function render(env, color) {
    if (!env) return '';
    if (env.ok) {
        if (env.text !== undefined) return env.text;
        return env.detail ? renderDetail(env, color) : renderTable(env, color);
    }
    return renderErrors(env, color);
}

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------

// '/a/b' -> { absolute: true, segs: ['a', 'b'] }, '' -> { absolute: false, segs: [] }
function splitPath(pathStr) {
    if (!pathStr) return { absolute: false, segs: [] };
    var s = pathStr;
    var absolute = false;
    if (s.charAt(0) === '/') { absolute = true; s = s.slice(1); }
    var raw = s.length ? s.split('/') : [];
    var segs = [];
    for (var i = 0; i < raw.length; i++) {
        if (raw[i] !== '') segs.push(raw[i]);
    }
    return { absolute: absolute, segs: segs };
}

// The child of that name or null. A segment is typed by a user or comes from a URL:
// "constructor" is no child.
function childOf(node, name) {
    return node && node.children && Object.prototype.hasOwnProperty.call(node.children, name)
        ? node.children[name] : null;
}

// The nodes from the root to that path, or null. `cwd` is such an array.
function resolvePath(root, cwd, parsed) {
    var base = parsed.absolute ? [root] : cwd.slice();
    for (var i = 0; i < parsed.segs.length; i++) {
        var seg = parsed.segs[i];
        if (seg === '.') continue;
        if (seg === '..') { if (base.length > 1) base.pop(); continue; }
        var child = childOf(base[base.length - 1], seg);
        if (!child) return null;
        base.push(child);
    }
    return base;
}

function pathToString(nodePath) {
    if (!nodePath || nodePath.length <= 1) return '/';
    var names = [];
    for (var i = 1; i < nodePath.length; i++) names.push(nodePath[i].name);
    return '/' + names.join('/');
}

// ---------------------------------------------------------------------------
// Grammar: from a line to (path, verb, words)
// ---------------------------------------------------------------------------

function isWs(ch) { return ch === ' ' || ch === '\t' || ch === '\n'; }

var ESCAPES = { '"': '"', '\\': '\\', n: '\n', r: '\r', t: '\t' };

// The words of a line, between blanks. A quote opens at the start of a word or after its
// first '=' (name="My Host", "My Host"); up to the next one blanks belong to the word, and
// \" \\ \n \r \t \uXXXX stand for a character. Anywhere else a quote or a backslash is a
// character like any other. Returns { words: [{ text, raw, quoted }] } — `raw` as it was
// typed, `quoted` when the whole word is in quotes — or { error }.
function splitWords(line) {
    var words = [];
    for (var i = 0; ;) {
        while (i < line.length && isWs(line.charAt(i))) i++;
        if (i >= line.length) return { words: words };
        var start = i, text = '', mayOpen = true;
        while (i < line.length && !isWs(line.charAt(i))) {
            var ch = line.charAt(i++);
            if (ch !== '"' || !mayOpen) {
                mayOpen = ch === '=' && text.indexOf('=') === -1;
                text += ch;
                continue;
            }
            for (ch = line.charAt(i++); ch !== '"'; ch = line.charAt(i++)) {
                if (i > line.length) return { error: 'the closing " is missing' };
                if (ch === '\\') {
                    ch = line.charAt(i++);
                    var hex = ch === 'u' ? line.substr(i, 4) : '';
                    if (/^[0-9a-f]{4}$/i.test(hex)) { ch = String.fromCharCode(parseInt(hex, 16)); i += 4; }
                    else if (ch in ESCAPES) ch = ESCAPES[ch];
                    else return { error: "unknown escape '\\" + ch + "' in quotes (a backslash: \\\\)" };
                }
                text += ch;
            }
            if (i < line.length && !isWs(line.charAt(i))) return { error: 'a blank is missing after the closing "' };
        }
        words.push({ text: text, raw: line.slice(start, i), quoted: line.charAt(start) === '"' });
    }
}

// Follow one word from the end of `work`: { path } where it leads to, with `verb` for the
// form /ip/address/print, { error } for a path that breaks off, null for no path at all.
// An absolute path is one only as the first word.
function followWord(word, first, root, work) {
    var tok = word.text, node = work[work.length - 1];
    if (word.quoted || (tok.indexOf('/') === -1 && tok !== '.' && tok !== '..')) {
        var child = childOf(node, tok);
        return child ? { path: work.concat(child) } : null;
    }
    var parsed = splitPath(tok);
    if (parsed.absolute && !first) return null;
    var to = resolvePath(root, work, parsed);
    if (to) return { path: to };
    var begins = parsed.absolute || resolvePath(root, work, { absolute: false, segs: parsed.segs.slice(0, 1) });
    if (!begins) return null;
    var verb = parsed.segs.pop();
    to = resolvePath(root, work, parsed);
    if (to && verb !== 'js' && tok.charAt(tok.length - 1) !== '/' && verbsFor(to[to.length - 1]).indexOf(verb) !== -1)
        return { path: to, verb: verb };
    return { error: 'no such path: ' + tok };
}

// The leading words that are a path are walked, the first other word is the verb:
//   { path: [..nodes], verb: 'print'|null, args: [..words] } or { error }
function parseLine(line, root, cwd) {
    var split = splitWords(line || '');
    if (split.error) return { error: split.error };
    var words = split.words, work = cwd.slice(), verb = null, i = 0;
    while (i < words.length && verb === null) {
        var step = followWord(words[i], i === 0, root, work);
        if (step && step.error) return { error: step.error };
        if (step) work = step.path;
        verb = step ? (step.verb || null) : words[i].text;
        i++;
    }
    return { path: work, verb: verb, args: words.slice(i) };
}

// 'a=b=c' -> { k: 'a', v: 'b=c' }, null without a '='.
function splitKv(tok) {
    var eq = tok.indexOf('=');
    if (eq === -1) return null;
    return { k: tok.slice(0, eq), v: tok.slice(eq + 1) };
}

// The words after a verb as opts for the model, or { errors } when one has no meaning there: a
// word that is dropped changes what the line does.
//   add                  -> { params: { field: v } }
//   set/remove <sel> ... -> { selector: '0,2-5'|name, params?: { field: v } }, with `exact`
//                           when it was in quotes; no selector for a singleton
//   find <field>=<v> ... -> { where: { field: v } }
//   print [where ..] [detail]
//   import file=<path> | <path>
// A verb of the node with a schema takes params; one without gets everything: `args`,
// `rawArgs` (as typed, with the quotes) and `params` for the words with a '='.
function parseArgs(verb, words, node) {
    var custom = customVerb(node, verb), opts = {}, errors = [], stray = [], i = 0;
    if (custom ? !custom.schema : verb === 'js' || verbsFor(node).indexOf(verb) === -1) {
        opts.args = words.map(function (w) { return w.text; });
        opts.rawArgs = words.map(function (w) { return w.raw; });
        var kvs = words.map(function (w) { return splitKv(w.text); }).filter(Boolean);
        if (kvs.length) opts.params = {};
        kvs.forEach(function (kv) { if (kv.k !== '__proto__') opts.params[kv.k] = kv.v; });
        return opts;
    }
    // The field=value words from here on, up to one that `other` takes.
    function fields(other) {
        var out = {}, n = 0;
        for (; i < words.length; i++) {
            var kv = splitKv(words[i].text);
            if (!kv) { if (!other || !other(words[i].text)) stray.push(words[i].text); continue; }
            if (kv.k === '' || kv.k === '__proto__') { errors.push({ msg: "unknown field '" + kv.k + "'" }); continue; }
            if (has(out, kv.k)) errors.push({ field: kv.k, msg: 'given twice' });
            out[kv.k] = kv.v;
            n++;
        }
        return n ? out : undefined;
    }
    function detail(word) {
        if (word !== 'detail' && word !== 'detail-only') return false;
        return opts.detail = true;
    }
    var hint = 'write <field>=<value>, and quotes around a value with blanks';
    if (custom || verb === 'add') {
        opts.params = fields();
    } else if (verb === 'set' || verb === 'remove') {
        if (node.kind !== 'singleton' && words.length) {
            opts.selector = words[0].text;
            if (words[0].quoted) opts.exact = true;
            i = 1;
        }
        if (verb === 'set') opts.params = fields();
        else hint = 'several rows: 0,2-5 or a,b';
    } else if (verb === 'find') {
        opts.where = fields();
    } else if (verb === 'print') {
        while (i < words.length && detail(words[i].text)) i++;
        if (i < words.length && words[i].text === 'where') {
            i++;
            opts.where = fields(detail);
            if (!opts.where && !stray.length) errors.push({ msg: 'where needs <field>=<value>' });
        } else {
            hint = 'print [where <field>=<value> ...] [detail]';
        }
    } else if (verb === 'import' && words.length) {
        var kv = splitKv(words[0].text);
        opts.params = { file: kv && kv.k === 'file' ? kv.v : words[0].text };
        i = 1;
        hint = 'quotes around a path with blanks';
    } else {
        hint = 'nothing goes here';
    }
    for (; i < words.length; i++) stray.push(words[i].text);
    if (stray.length) errors.unshift({ msg: 'unexpected ' + stray.map(function (w) { return "'" + w + "'"; }).join(' ') +
                                            ' (' + hint + ')' });
    return errors.length ? { errors: errors } : opts;
}

// ---------------------------------------------------------------------------
// Completion
// ---------------------------------------------------------------------------

// The verbs of a node: the built-in ones of its kind, then its own. One of its own with the
// name of a built-in one is taken instead of that (execVerb).
function verbsFor(node) {
    if (!node) return [];
    var v = node.kind === 'resource'
        ? ['print', 'add', 'set', 'remove', 'find']
        : (node.kind === 'singleton' ? ['print', 'set'] : ['print']);
    // Everywhere: js belongs to the grammar, export takes the whole subtree, import replays
    // lines from anywhere.
    v.push('js', 'export', 'import');
    (node.customVerbs || []).forEach(function (cv) { if (v.indexOf(cv.name) === -1) v.push(cv.name); });
    return v;
}

function commonPrefix(strings) {
    if (!strings.length) return '';
    var p = strings[0];
    for (var i = 1; i < strings.length; i++) {
        var s = strings[i];
        var j = 0;
        while (j < p.length && j < s.length && p.charAt(j) === s.charAt(j)) j++;
        p = p.slice(0, j);
        if (!p) break;
    }
    return p;
}

function uniqSorted(arr) {
    return arr.slice().sort().filter(function (s, i, all) { return !i || s !== all[i - 1]; });
}

// ---------------------------------------------------------------------------
// Help: '?' for a node, 'verb ?' for a verb
// ---------------------------------------------------------------------------

// How a parameter of a typed verb is written: delay=<0..60>, in brackets when it may be
// left out.
function paramUsage(f) {
    var what = f.type === 'enum' ? f.values.join('|')
             : f.min !== undefined || f.max !== undefined
               ? (f.min === undefined ? '' : f.min) + '..' + (f.max === undefined ? '' : f.max)
             : f.type;
    var text = f.name + '=<' + what + '>';
    return f.required ? text : '[' + text + ']';
}

function helpText(node, verb) {
    var custom = verb && customVerb(node, verb);
    if (custom) {
        var usage = custom.schema ? '  ' + [verb].concat(custom.schema.map(paramUsage)).join(' ') : '';
        return [custom.help || (usage ? verb : "no help for '" + verb + "'"), usage].filter(Boolean).join('\n');
    }
    if (verb) {
        if (verb === 'print') {
            return 'print — list items\n' +
                   '  print [where <field>=<value> ...] [detail]\n' +
                   '  detail: a line per field';
        }
        if (verb === 'add') {
            return 'add — create an item\n  add <field>=<value> ...\n  a value with blanks: <field>="..."';
        }
        if (verb === 'set' && node && node.kind === 'singleton') {
            return 'set — change fields\n  set <field>=<value> ...';
        }
        if (verb === 'set' || verb === 'remove') {
            return (verb === 'set' ? 'set — update item(s)\n  set <selector> <field>=<value> ...'
                                   : 'remove — delete item(s)\n  remove <selector>') +
                   '\n  selector: a name, or the rows of the last print here: 0,2-5';
        }
        if (verb === 'find') {
            return 'find — list items matching all field=value (sets indices)\n' +
                   '  find <field>=<value> ...';
        }
        if (verb === 'js') {
            return 'js — evaluate JavaScript via the qorejs REPL (same engine)\n' +
                   '  js <code>   one-shot eval (qorejs globals: QFile, argv, ...)\n' +
                   '  js          enter JS mode (.exit to return)';
        }
        if (verb === 'export') {
            return 'export — emit a replayable command script for this subtree\n' +
                   '  export      `add ...` lines (this node, or all descendants of a container)';
        }
        if (verb === 'import') {
            return 'import — replay a command script (the mirror of export)\n' +
                   '  import file=<path>   run each line through dispatch (skips blanks + #)';
        }
        return "no help for '" + verb + "'";
    }
    var lines = [];
    if (node && node.children) {
        var ck = Object.keys(node.children);
        if (ck.length) {
            lines.push('Submenus:');
            lines.push('  ' + ck.join('  '));
        }
    }
    var vs = verbsFor(node);
    if (vs.length) {
        lines.push('Commands:');
        lines.push('  ' + vs.join('  '));
    }
    if (node && node.schema && node.schema.length) {
        var fields = [];
        for (var i = 0; i < node.schema.length; i++) fields.push(node.schema[i].name);
        lines.push('Fields:');
        lines.push('  ' + fields.join('  '));
    }
    return lines.length ? lines.join('\n') : '(no help available)';
}

// ---------------------------------------------------------------------------
// cli.tree(): the calls of a front-end, with the state of its session
// ---------------------------------------------------------------------------

function createCli(rootDef) {
    var root = buildTree(rootDef).root;
    var session = { cwd: [root], lastPrintOrder: [], lastPrintNode: null, jsMode: false, jsBuffer: '', jsEvaluating: false, color: false };

    function node(pathStr) {
        var p = resolvePath(root, [root], splitPath(pathStr));
        return p ? p[p.length - 1] : null;
    }

    // Calls cb() after a change that its backend tells of, also one that `set` made; what is
    // new has to be read. Returns the function that ends it. With a backend without
    // onChanged() (array, sql, live) nothing ever comes.
    function subscribe(pathStr, cb) {
        if (typeof cb !== 'function') return function () {};
        var n = node(pathStr);
        if (!n) return function () {};
        if (!n._subs) n._subs = [];
        var sub = { call: cb };
        n._subs.push(sub);
        if (!n._onChangedWired && n.backend && typeof n.backend.onChanged === 'function') {
            n._onChangedWired = true;
            n._onChangedUnsub = n.backend.onChanged(function () { fireSubs(n); });
        }
        return function () {
            var i = n._subs.indexOf(sub);
            if (i < 0) return;
            n._subs.splice(i, 1);
            sub.call = null;
            if (n._subs.length || !n._onChangedWired) return;
            n._onChangedWired = false;
            if (typeof n._onChangedUnsub === 'function') n._onChangedUnsub();
        };
    }

    function fireSubs(n) {
        // A subscriber may unsubscribe, itself or another; one that throws must not keep the
        // others from hearing it.
        n._subs.slice().forEach(function (sub) {
            try { if (sub.call) sub.call(); } catch (e) { /* swallow */ }
        });
    }

    // The numbers of the last print or find are what a later set or remove refers to.
    function runVerb(n, verbName, opts) {
        var env;
        try {
            if (verbName === 'import') env = doImport(opts);
            else env = execVerb(n, verbName, opts, session);
        } catch (e) {
            // What a backend refuses. Mistakes in the declaration have thrown long before.
            return errEnvelope(null, messageOf(e));
        }
        if (env.ok && (verbName === 'print' || verbName === 'find') && env.items) {
            session.lastPrintOrder = env.items;
            session.lastPrintNode = n;
        }
        return env;
    }

    // Runs the lines of an export: blank ones and those with a '#' are skipped, a failure does
    // not stop it. Where the user is, in JavaScript mode or not, and what the numbers refer to
    // is the same afterwards. A file may import another one, itself too: hence the limit.
    var REPLAY_MAX_DEPTH = 8;
    var replayDepth = 0;
    function replay(text) {
        if (replayDepth >= REPLAY_MAX_DEPTH) {
            return errEnvelope(null,
                'import nested deeper than ' + REPLAY_MAX_DEPTH + ' (recursive import?)');
        }
        replayDepth++;
        var saved = Object.assign({}, session);
        session.jsMode = session.jsEvaluating = false;
        session.jsBuffer = '';
        try {
            var lines = String(text == null ? '' : text).split('\n');
            var errors = [];
            var pending = [];
            var ran = 0;
            for (var i = 0; i < lines.length; i++) {
                // In a JavaScript block the blanks may be part of a text.
                var line = session.jsMode ? lines[i].replace(/\r$/, '') : lines[i].trim();
                if (!session.jsMode && (!line || line.charAt(0) === '#')) continue;
                var out = dispatchOk(line);
                ran++;
                if (!out.ok) {
                    errors.push({ msg: line + '  ->  ' + out.text });
                }
                if (out.pending) pending.push(lateFailure(line, out.pending));
            }
            if (session.jsBuffer) errors.push({ msg: 'the script ends inside of a JavaScript block' });
            var summary = 'imported ' + (ran - errors.length) + '/' + ran + ' command(s)';
            var env = errors.length
                ? { ok: false, errors: errors, text: summary }
                : { ok: true, text: summary };
            if (pending.length) env.pending = Promise.all(pending).then(function (late) {
                late = late.filter(Boolean);
                return late.length ? { ok: false, errors: late } : { ok: true, text: '' };
            });
            return env;
        } finally {
            replayDepth--;
            Object.assign(session, saved);
        }
    }

    // The error of a line that is still at work, or null.
    function lateFailure(line, pending) {
        return pending.then(function (end) {
            return end.ok ? null : { msg: line + '  ->  ' + end.text };
        });
    }

    function doImport(opts) {
        var file = opts && opts.params && opts.params.file;
        if (!file) return errEnvelope(null, "import needs file=<path>");
        var f = new QFile(file);
        if (!f.open(QIODevice.ReadOnly)) return errEnvelope(null, "cannot open '" + file + "'");
        var text = f.readAll().toString();
        f.close();
        return replay(text);
    }

    function exec(pathStr, verbName, opts) {
        var n = node(pathStr);
        if (!n) return errEnvelope(null, 'no such path: ' + pathStr);
        return runVerb(n, verbName, opts);
    }

    function prompt() {
        if (session.jsMode) {
            return session.jsBuffer ? '... ' : '[js] ' + pathToString(session.cwd) + '> ';
        }
        return '[cli] ' + pathToString(session.cwd) + '> ';
    }

    // --- `js` ---------------------------------------------------------------
    // Belongs to the grammar and comes before parseLine(), which would take the code apart.
    // It runs in the engine of the script, so it sees the script's objects.
    function firstToken(raw) {
        var i = 0;
        while (i < raw.length && isWs(raw.charAt(i))) i++;
        var start = i;
        while (i < raw.length && !isWs(raw.charAt(i))) i++;
        return raw.slice(start, i);
    }
    // What comes after the first word, with its blanks as they are.
    function afterFirstToken(raw) {
        var i = 0;
        while (i < raw.length && isWs(raw.charAt(i))) i++;
        while (i < raw.length && !isWs(raw.charAt(i))) i++;
        while (i < raw.length && isWs(raw.charAt(i))) i++;
        return raw.slice(i);
    }
    function trimEnds(s) {
        var a = 0, b = s.length;
        while (a < b && isWs(s.charAt(a))) a++;
        while (b > a && isWs(s.charAt(b - 1))) b--;
        return s.slice(a, b);
    }

    // `js <code>` runs it, `js` alone changes to JavaScript mode.
    function jsVerb(raw) {
        var code = afterFirstToken(raw);
        if (!trimEnds(code)) {
            session.jsMode = true;
            session.jsBuffer = '';
            return { ok: true, text: 'JS mode — lines eval as qorejs (.exit to return).' };
        }
        if (typeof repl === 'undefined') {
            return { ok: false, text: 'failure — js verb needs the qorejs `repl` global' };
        }
        try {
            return { ok: true, text: repl.evaluate(code) };
        } catch (e) {
            return { ok: false, text: 'failure — ' + (e && e.message ? e.message : String(e)) };
        }
    }

    // A line in JavaScript mode: it runs when the block is complete, '.exit' leaves the mode.
    function jsModeLine(raw) {
        if (trimEnds(raw) === '.exit') {
            session.jsMode = false;
            session.jsBuffer = '';
            return { ok: true, text: 'Left JS mode.' };
        }
        if (typeof repl === 'undefined') {
            session.jsMode = false;
            session.jsBuffer = '';
            return { ok: false, text: 'failure — js verb needs the qorejs `repl` global' };
        }
        session.jsBuffer = session.jsBuffer ? session.jsBuffer + '\n' + raw : raw;
        if (repl.isComplete(session.jsBuffer)) {
            var src = session.jsBuffer;
            session.jsBuffer = '';
            // The code may call tree.dispatch(): that line is one for the CLI.
            session.jsEvaluating = true;
            try { return { ok: true, text: repl.evaluate(src) }; }
            catch (e) { return { ok: false, text: 'failure — ' + (e && e.message ? e.message : String(e)) }; }
            finally { session.jsEvaluating = false; }
        }
        return { ok: true, text: '' };   // the block goes on
    }

    // { ok, text }. The text alone does not tell: what a line shows may well begin with
    // "failure".
    function dispatchOk(line) {
        var raw = String(line == null ? '' : line);

        // While such a block runs, a line comes from its code (jsModeLine).
        if (session.jsMode && !session.jsEvaluating) {
            return jsModeLine(raw);
        }

        // Only as the first word: it has no node, so `interface js` is an unknown verb.
        if (firstToken(raw) === 'js') {
            return jsVerb(raw);
        }

        var p = parseLine(raw, root, session.cwd);
        if (p.error) return { ok: false, text: 'failure — ' + p.error };
        var wantsHelp = false;
        if (p.verb === '?') { wantsHelp = true; p.verb = null; }
        else if (p.args.length && p.args[p.args.length - 1].raw === '?') wantsHelp = true;
        if (wantsHelp) {
            return { ok: true, text: helpText(p.path[p.path.length - 1], p.verb) };
        }
        if (!p.verb) {
            session.cwd = p.path;   // a path alone goes there
            return { ok: true, text: '' };
        }
        var n = p.path[p.path.length - 1];
        var opts = parseArgs(p.verb, p.args, n);
        var env = opts.errors ? { ok: false, errors: opts.errors } : runVerb(n, p.verb, opts);
        return outcomeOf(env);
    }

    // { ok, text }, and `pending`, a promise of the same, while a verb is not done.
    function outcomeOf(env) {
        var out = { ok: env.ok !== false, text: render(env, session.color) };
        if (env.pending) out.pending = env.pending.then(outcomeOf);
        return out;
    }

    // The text of dispatchOk(). What a verb has to say only later goes to `later(text)`, or to
    // the console.
    function dispatch(line, later) {
        var out = dispatchOk(line);
        if (out.pending) out.pending.then(function (end) {
            if (end.text) (later || console.log)(end.text);
        });
        return out.text;
    }

    function help(line) {
        var p = parseLine(line, root, session.cwd);
        if (p.error) return 'failure — ' + p.error;
        return helpText(p.path[p.path.length - 1], p.verb);
    }

    // { start, prefix, common, candidates }, as repl.complete() returns it: the children and
    // verbs that begin with what is there after the last '/'. Without a prefix it is all of
    // them. The words after a verb are not completed.
    function complete(line, cursor) {
        if (session.jsMode && typeof repl !== 'undefined' && repl.complete) {
            return repl.complete(line, cursor);
        }
        if (cursor < 0) cursor = 0;
        if (cursor > line.length) cursor = line.length;
        // Behind `js ` it is JavaScript; the positions count from the start of the line.
        if (firstToken(line) === 'js' && typeof repl !== 'undefined' && repl.complete) {
            var off = 0;
            while (off < line.length && isWs(line.charAt(off))) off++;
            while (off < line.length && !isWs(line.charAt(off))) off++;
            while (off < line.length && isWs(line.charAt(off))) off++;
            if (off > 0 && isWs(line.charAt(off - 1)) && cursor >= off) {
                var sub = repl.complete(line.slice(off), cursor - off);
                return {
                    start: sub.start + off,
                    prefix: sub.prefix,
                    common: sub.common,
                    candidates: sub.candidates
                };
            }
        }
        var start = cursor;
        while (start > 0) {
            var ch = line.charAt(start - 1);
            if (ch === ' ' || ch === '\t' || ch === '\n') break;
            start--;
        }
        var token = line.slice(start, cursor);
        var lastSlash = token.lastIndexOf('/');
        var pathPart = lastSlash >= 0 ? token.slice(0, lastSlash + 1) : '';
        var seg = lastSlash >= 0 ? token.slice(lastSlash + 1) : token;
        var segStart = start + lastSlash + 1;

        var before = line.slice(0, start);
        var ctx = parseLine(before + pathPart, root, session.cwd);
        var ctxNode = ctx.error || ctx.verb ? null : ctx.path[ctx.path.length - 1];

        // In a path with slashes a folder ends with one, so that the next Tab goes on in it.
        var slashStyle = lastSlash >= 0;
        var raw = [];
        if (ctxNode) {
            if (ctxNode.children) {
                var ck = Object.keys(ctxNode.children);
                for (var i = 0; i < ck.length; i++) {
                    var child = ctxNode.children[ck[i]];
                    var isContainer = child && child.children &&
                                      Object.keys(child.children).length > 0;
                    raw.push(slashStyle && isContainer ? ck[i] + '/' : ck[i]);
                }
            }
            // Only the first word of a line can be `js` (dispatchOk).
            var atFirstToken = pathPart === '' && /^\s*$/.test(before);
            var vs = verbsFor(ctxNode);
            for (var j = 0; j < vs.length; j++) {
                if (vs[j] === 'js' && !atFirstToken) continue;
                raw.push(vs[j]);
            }
        }
        var filtered = [];
        for (var k = 0; k < raw.length; k++) {
            if (raw[k].indexOf(seg) === 0) filtered.push(raw[k]);
        }
        filtered = uniqSorted(filtered);
        return {
            start: segStart,
            prefix: seg,
            common: filtered.length ? commonPrefix(filtered) : seg,
            candidates: filtered
        };
    }

    function setColor(on) { session.color = !!on; }

    // --- openModal() --------------------------------------------------------
    // A verb runs inside dispatch(), and the terminal is the front-end's. The handler that the
    // front-end has set puts the document up when dispatch() is done (lib/cli-tui.qml), and
    // settles the promise with its result. Without a handler (a pipe) the promise is rejected.
    var modalHandler = null;

    // fn(url, props, settle, fail), or null.
    function setModalHandler(fn) {
        modalHandler = (typeof fn === 'function') ? fn : null;
    }
    function modalSupported() { return modalHandler !== null; }

    // The arguments of a free-form verb from one line, for a view with a field for them:
    // what its run() gets as opts, or { errors }.
    function args(line) {
        var split = splitWords(String(line));
        return split.error ? { errors: [{ msg: split.error }] } : parseArgs('', split.words, null);
    }

    // Ctrl-C in a front-end: forget the lines of a JavaScript block that is not complete.
    // Returns whether there was one.
    function cancelLine() {
        var had = session.jsBuffer !== '';
        session.jsBuffer = '';
        return had;
    }

    function openModal(url, props) {
        return new Promise(function (resolve, reject) {
            if (!modalHandler) {
                reject(new Error('this host cannot run a modal TUI'));
                return;
            }
            modalHandler(String(url), props || {}, resolve, function (msg) {
                reject(msg instanceof Error ? msg : new Error(String(msg)));
            });
        });
    }

    return {
        root: root,
        node: node,
        exec: exec,
        dispatch: dispatch,
        dispatchOk: dispatchOk,
        replay: replay,
        prompt: prompt,
        complete: complete,
        help: help,
        args: args,
        cancelLine: cancelLine,
        cellWidth: cellWidth,
        setColor: setColor,
        subscribe: subscribe,
        setModalHandler: setModalHandler,
        modalSupported: modalSupported,
        openModal: openModal
    };
}

// The URL of a file beside this module. A folder name may have a '#', '?' or '%' in it.
function besideUrl(name) {
    var path = __dirname + '/' + name;
    if (path.charAt(0) === ':') return 'qrc' + path;
    return 'file://' + encodeURI(path).replace(/[?#]/g, encodeURIComponent);
}

// Puts the line front-end (lib/cli-tui.qml) on the terminal and returns it; it stays until
// Ctrl-D.
function runTui(core) {
    if (typeof Qt === 'undefined')
        throw new Error('cli.runTui needs a QML host (Qt global) — run under qorejs');
    var url = besideUrl('cli-tui.qml');
    var comp = Qt.createComponent(url);
    // Ready is 1; a local file is loaded at once. The enum is not there in plain JavaScript.
    if (comp.status !== 1)
        throw new Error('cli.runTui: ' + comp.errorString());
    if (typeof core.setColor === 'function') core.setColor(true);
    var region = comp.createObject(null, { core: core });
    if (region === null)
        throw new Error('cli.runTui: failed to instantiate ' + url);

    // The region does not count for the EventTracker, so qorejs would end when the script is
    // through. A timer that never fires holds it; Qt.quit() ends it all the same.
    if (typeof setInterval === 'function')
        setInterval(function () {}, 0x7fffffff);
    return region;
}

// The tree, a table and forms on the full screen (lib/cli-view.qml). `pathStr`: where to
// begin. opts.pollMs: read the rows again in this interval, for backends that cannot tell of a
// change; 0 (the default) never does.
function runView(core, pathStr, opts) {
    if (typeof Qt === 'undefined')
        throw new Error('cli.runView needs a QML host (Qt global) — run under qorejs');
    var url = besideUrl('cli-view.qml');
    var comp = Qt.createComponent(url);
    if (comp.status !== 1)     // Ready, as in runTui()
        throw new Error('cli.runView: ' + comp.errorString());
    if (typeof core.setColor === 'function') core.setColor(true);
    var init = {
        core: core,
        startPath: pathStr || '/',
        pollMs: (opts && opts.pollMs) ? opts.pollMs : 0
    };
    var screen = comp.createObject(null, init);
    if (screen === null)
        throw new Error('cli.runView: failed to instantiate ' + url);
    if (typeof setInterval === 'function')
        setInterval(function () {}, 0x7fffffff);   // as in runTui()
    return screen;
}

module.exports = {
    tree: createCli,
    runTui: runTui,
    runView: runView,
    resource: resource,
    singleton: singleton,
    container: container,
    array: arrayBackend,
    sql: sqlBackend,
    qobject: qobjectBackend,
    live: liveBackend,
    verb: verb,
    render: render,
    quote: quoteWord
};
