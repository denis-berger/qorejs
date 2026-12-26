// lib/cli.js — hierarchical CLI framework (RouterOS-style modal command tree).
//
// A tree of nodes with fields, rows and verbs is declared once and used by a line CLI
// (runTui), a fullscreen view (runView) and a web page (lib/cli-web). How to use it:
// docs/qorejs/15-cli.md. Why it is like this: plans/018-hierarchical-cli.md.
//
// Three layers, and the front-ends rely on the split:
//   1. Model   — tree + schemas + backends; verbs return a structured envelope,
//                never formatted text. Reached via tree.exec(path, verb, opts).
//   2. Grammar — line parsing (paths, verbs, selectors, param=value), completion,
//                ?-help. Turns a line into a model call. (dispatch/complete/help)
//   3. Renderer— turns an envelope into output (text table / detail / errors).
//
// ES5 only — V4 (Qt 6.8) has no async/await (quirk #2), no object spread (quirk
// #37; use Object.assign), no globalThis (quirk #32). Matches lib/test.js style.

// ---------------------------------------------------------------------------
// Schema layer (open-q #3: terse-with-normalization)
// ---------------------------------------------------------------------------

function has(object, key) { return Object.prototype.hasOwnProperty.call(object, key); }

var FIELD_TYPES = { string: 1, int: 1, float: 1, bool: 1, enum: 1 };

// Normalize one field spec into a canonical bag.
//   'string'            -> { type: 'string' }
//   ['a','b']           -> { type: 'enum', values: ['a','b'] }   (array = enum shorthand)
//   { type:'int', ... } -> passthrough bag (unknown keys tolerated — #12 UI-hint seam)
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
    // validate / complete callbacks: type-check only (presence is enough).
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
    // Unknown keys are deliberately tolerated (the #12 UI-hint seam).
}

// Declared schema is an object keyed by field name; normalized to an ordered
// array [{ name, ...bag }, ...] so column order is stable and `name` is a
// regular field. Object key order is reliable in V4 for string keys, but the
// array form survives future edits and gives renderers/completers one shape.
function normalizeSchema(schemaDecl) {
    if (schemaDecl === null || typeof schemaDecl !== 'object') {
        throw new Error("cli: schema must be an object");
    }
    var out = [];
    var keys = Object.keys(schemaDecl);
    for (var i = 0; i < keys.length; i++) {
        var k = keys[i];
        var field = Object.assign({ name: k }, normalizeField(k, schemaDecl[k]));
        // Contradictory by construction: add can't supply a readOnly field
        // (validation rejects it) yet required demands it, and export skips
        // readOnly fields so the emitted `add` line can't replay either.
        // Programmer error — throw at tree-build like the other decl checks.
        if (field.required && field.readOnly) {
            throw new Error("cli: field '" + k + "' cannot be both required and readOnly");
        }
        out.push(field);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Backend layer (open-q #1: dumb CRUD; explorer needs list() only)
// ---------------------------------------------------------------------------

// In-memory array backend with full CRUD. The opaque `id` is backend-chosen:
// each item is decorated with `id` (auto-assigned sequential unless the item
// already carries one) and the framework passes it back untouched to
// update/remove (design #1 — id is never interpreted, only echoed). list()/get()
// return copies so callers can mutate freely. Filters stay framework-side
// (design #1: where/find = filter over list()). No two rows have the same id.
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

// SQL backend (sequencing step 3a): full CRUD over one table of a QSqlDatabase.
// Same dumb-CRUD contract as arrayBackend — the opaque `id` is the row's
// primary-key value. opts.key names that column (default 'id'); each row read is
// decorated with `.id = row[key]` so selectors/dedup see the same opaque id
// arrayBackend produces. Only bound `?` values ever carry CLI input; `table` and
// the column names come from the trusted tree declaration. Columns are quoted, so
// `order` or `shell-port` are fine; so is a table with a name like `my-net`, while
// one with quotes or parentheses in it is taken as the SQL it is.
//
// The key may be auto-generated (INTEGER PRIMARY KEY: an `add` that leaves it
// out gets id = lastInsertId()) or NATURAL (opts.key names a column the schema
// declares, e.g. 'name': `add` supplies it, so id = that value; a `set` that
// changes it re-reads the row under the new key). bindSchema(schema) — called
// by the tree builder with the node's resolved schema — tells the otherwise
// type-blind backend which columns are BOOL fields, so reads turn the 0/1 that
// SQLite stores back into true/false (where/find, print and export then see a
// real boolean, exactly as with arrayBackend). QSqlQuery is require()'d lazily
// so lib/cli.js stays QtCore-pure unless a SQL backend is actually wired; a
// missing Qore.Sql plugin throws at that require site, as documented. When
// opts.key names a non-'id' column, the decoration shadows any real `id`
// column on reads (row.id is ALWAYS the opaque key — the framework echoes it
// back to get/update/remove, which query the key column); alias the id column
// in a view or rename it if both must be visible.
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
    // The statement with its values, run; it throws what the database says.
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
            // ORDER BY pins row order: without it the engine may shuffle rows
            // between runs, churning export line order (index selectors are
            // immune — they resolve via the session's lastPrintOrder).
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
        // For a verb that writes several rows: all or none (writeRows). null when there is
        // no transaction to be had, also because the script has one open.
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

// QObject backend (sequencing step 3b): a LIVE view of one QObject. print reads
// its current properties each call (so external mutations show up), set writes
// them through to the real object. Schema is reflected from the QMetaObject via
// `repl.schemaOf(obj)` (open-q #1 — backend.schema()), so a QObject node gets
// its field list + types + readOnly for free; the embedder overrides by
// declaring `schema` on the node (node wins, e.g. to curate a subset).
//
// It is a single-row backend (a singleton), so add/remove are meaningless —
// they throw, and runVerb renders that as a failure envelope (design #13). The
// opaque id is a fixed sentinel; nothing resolves it but the one-row set path.
// JS reads/writes the QObject's Q_PROPERTYs directly (probe: `t.interval=777`
// round-trips; inherited readable props visible — quirk #20), so no C++ per-
// field access is needed beyond schema reflection.
function qobjectBackend(obj) {
    var ID = 'self';
    var declared = null;     // the fields of the node
    // repl.schemaOf returns the declaration-object form normalizeSchema consumes; a
    // non-Qt obj yields {} (no fields).
    function reflect() {
        return ((typeof repl !== 'undefined' && repl.schemaOf) ? repl.schemaOf(obj) : null) || {};
    }
    function schema() {
        // QObject::objectName is inherited noise on every node (it would leak into every
        // print/export); an embedder who wants it declares it in the node schema (node wins).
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
    // Enum Q_PROPERTYs read as their underlying int from JS, but schemaOf lists
    // the key NAMES under `values` with the matching ints under `numbers`
    // (aligned). Map both ways so a qobject enum round-trips as a key string
    // exactly like an array/sql enum: `print` shows the key, `set` accepts the
    // key and writes the int the property's WRITE function expects.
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
        // Reading obj[name] live each call is what makes this a view, not a copy.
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
        // onChanged (open-q "change notification"): connect each unique NOTIFY
        // signal (carried per field by schemaOf as `notify`) so a view refreshes
        // on an out-of-band property change. Because a write — whether from a
        // CLI `set` or a direct JS assignment — routes through Qt's WRITE
        // function, which emits NOTIFY, this ONE channel surfaces BOTH in-band
        // and out-of-band changes; no separate dispatch-time fan-out is needed.
        // Several props may share one NOTIFY signal (a bare `changed()`), so
        // dedupe by signal name. Returns an unsubscribe that disconnects all.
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
                var sig = obj[sigName];   // Qt signal exposed as connectable value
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

// Live-system backend (sequencing step 3c): a view over a function that returns
// fresh OS state on every read. readFn() -> item[] is re-run on each list()/get
// (so an external change shows on the next print) — the distinguishing trait vs
// array (static), sql (table), qobject (one object). The opaque id is a NATURAL
// key (interface name, pid, hostname) via opts.key (default 'name'), decorated
// as `item.id = item[key]` — live data has stable names, not generated ids.
//
// Read-only by default: add/remove always throw, and so does `set` unless opts.update(id, patch) is supplied (e.g. a writable
// /sys knob). The throws land as failure envelopes via runVerb (design #13).
// opts.schema (declaration-object form) surfaces through backend.schema() so a
// node with no declared schema still gets a field list; the node declaration
// wins via resolveSchema (curate a subset / fix types). Works under resource
// (multi-row) and singleton (one-row) node kinds alike.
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
            // The rows may be the script's own.
            out.push(it.id === undefined && it[key] !== undefined ? Object.assign({}, it, { id: it[key] }) : it);
        }
        return out;
    }
    return {
        schema: opts.schema ? function () { return opts.schema; } : undefined,
        // Optional backend capability hint: a projection leaves out the
        // controls for a verb whose cap is false (an absent `caps`, or an
        // absent key, means supported). Only a hint — the throws below are
        // still the enforcement.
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
// Node constructors + tree builder
// ---------------------------------------------------------------------------
//
// `resource`/`singleton`/`verb` return marker objects; `tree()` walks the
// declaration and builds real nodes. A plain object in the declaration becomes a
// container whose keys are child nodes (§command tree sketch).

function resource(spec) { return { __cli: 'resource', spec: spec || {} }; }
function singleton(spec) { return { __cli: 'singleton', spec: spec || {} }; }
// An EXPLICIT container — a plain object in the declaration is still a bare
// container (unchanged), but that form has nowhere to hang custom verbs. This
// marker carries `children` (the same object form) plus `verbs`, so a tool whose
// ROOT is a set of actions over sub-nodes (`/session`, `/status`) can have both;
// without it a root with verbs would have to be a `singleton`, forfeiting
// children entirely. execCustomVerb/verbsFor were already kind-agnostic.
function container(spec) { return { __cli: 'container', spec: spec || {} }; }
// `params` is either the legacy free-form list (an array, never read — the
// handler parses opts.args itself) or a SCHEMA-SHAPED object (the field bag
// `schema:` takes). A schema makes the verb typed (plans/done/024-cli-wui.md §4.2):
// opts.params is validated + coerced + defaulted like `add` before run() sees
// it — on every front-end, so the web form and a typed line get the same
// errors — and a projection can render a form from `schema`.
function verb(name, run, params, help) {
    var typed = params !== null && typeof params === 'object' && !Array.isArray(params);
    return {
        __cli: 'verb', name: name, run: run,
        params: typed ? [] : (params || []),
        schema: typed ? normalizeSchema(params) : null,
        help: help || ''
    };
}

// Resolve a node's schema: the declaration wins, else ask the backend (open-q
// #1 — "schema() may come from the backend or the node declaration; node wins").
// cli.qobject uses backend.schema() = repl.schemaOf(obj) to reflect a live
// QObject's Q_PROPERTYs; array/sql backends offer none, so the node must
// declare. Returns a normalized schema array.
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
        // Singleton: a one-row node over a single object. Default backend is an
        // empty array row (the explorer stub); cli.qobject(obj) makes it a LIVE
        // view of a QObject — print reads its props, set writes them through.
        node.kind = 'singleton';
        node.backend = def.spec.backend || arrayBackend([{}]);
        node.schema = resolveSchema(def.spec.schema, node.backend);
        if (typeof node.backend.bindSchema === 'function') node.backend.bindSchema(node.schema);
        node.nameField = def.spec.nameField || 'name';
        // Custom verbs are not a resource-only affordance: a singleton is where
        // an ACTION most often belongs (a device node's `reboot`, a remote
        // proxy's `toggle`) — the object has no rows to select, so a verb is
        // the only way to express something that isn't a property write.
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

// A verb that a line can never reach is a mistake in the declaration: a child of that
// name comes first, `js` and `import` belong to the grammar. A built-in name (`print`) is
// fine, the node's own verb is taken instead.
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
// Model exec layer — verbs execute here and return structured envelopes (#11)
// ---------------------------------------------------------------------------

function errEnvelope(field, msg) {
    var e = { msg: msg };
    if (field) e.field = field;
    return { ok: false, errors: [e] };
}

// Run a custom verb declared on the node (cli.verb(name, run, params)). The
// handler is called run(node, opts, session) and returns an envelope; a bare
// value (string/undefined) is wrapped so simple verbs need not know the shape. A verb
// that is not done yet returns a promise of either: the envelope then has it as `pending`,
// a promise of the envelope that is never rejected.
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
    // export is kind-agnostic (containers recurse), so handle it before the
    // per-kind verb switch.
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

// The rows whose fields have the values of `where`, as a print envelope. Those come as
// text: they are read like the ones of `set`, so 'up=yes' finds a true. `field=` finds rows
// without a value.
function selectItems(items, where, schema, opts) {
    var errs = [], tests = [];
    Object.keys(where || {}).forEach(function (k) {
        // Every row has an id, in the schema or not.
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

// find == print where <expr>: a filtered list that also establishes
// lastPrintOrder (runVerb), so its indices feed a later set/remove.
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
// CRUD layer — add/set/remove/find + schema validation + selectors (step 2)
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

// Coerce a CLI string value to the field's type. Returns {value} or {error}. The whole
// text has to be a number: '12abc', '1.5' and '1e3' are no int.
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
    return { value: raw };  // string / enum (enum validated against values below)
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

// Validate + coerce params against schema. Mutates `params` in place to hold
// coerced values. Accumulates ALL errors so one round-trip fixes a whole bad
// add/set (open-q #13). opts.update relaxes required + readOnly checks (set).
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

// Resolve a selector (open-q #5) to items. v1: index '3', comma list '0,2,5',
// range '2-5' (refer to lastPrintOrder — the most recent print/find order), or a
// bare name (matched against the current list by nameField). `exact`: the whole
// text is one name, also '42' or 'a,b' (a selector in quotes). Returns
// { items:[...], errors:[...] }; items de-duped by id, order preserved.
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

// Resolve opts.ids — the opaque row ids a VIEW holds (plans/done/024-cli-wui.md §4.1).
// An index refers to the session's last print and a name need not be unique, so
// a view that rendered rows and then acts on one (cli-view's form, a web row
// button) must name the row by id: if the list changed in between, an index
// would hit a neighbour, an id hits the same row or nothing. Exact match on
// String(id); a missing id is an error, never skipped. Not exposed by the line
// grammar (ids are opaque, not something to type). Same {items, errors} shape
// as resolveSelector, so the callers stay one code path.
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
            // An id-less row (a liveBackend whose rows lack the key field) is
            // UNNAMEABLE, not named "undefined" — skip it, or String() would
            // make it match ids:[undefined] and delete a row nobody targeted.
            if (currentList[k].id === undefined) continue;
            if (String(currentList[k].id) === key) { hit = currentList[k]; break; }
        }
        if (hit) items.push(hit);
        else errors.push({ msg: "row " + key + " no longer exists" });
    }
    return { items: items, errors: errors };
}

// opts.ids OR opts.selector — never both (ambiguous: which one wins would be
// a silent guess).
function resolveTargets(node, opts, session) {
    if (opts.ids !== undefined) {
        if (opts.selector !== undefined && opts.selector !== '')
            return { items: [], errors: [{ msg: 'give ids or a selector, not both' }] };
        return resolveIds(node.backend.list(), opts.ids);
    }
    // An index counts in the last print of THIS node: the row of another one with that
    // number has an id too, and it would name some row here.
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

// Singleton set: no selector — the node is one row, so every field=value applies
// to it. The "real singleton" the print-only stub has been awaiting (the qobject
// backend is the live case; arrayBackend([{}]) still works for a static one).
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
// export — emit a replayable command script (design #7: CLI command syntax)
// ---------------------------------------------------------------------------

// Absolute '/a/b' path of a node, walked from the node itself (root has no
// parent, so its own name — '' — is skipped). Independent of session cwd, so
// exported lines carry the full path and replay from anywhere.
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

// field=value tokens for the schema fields present on an item (undefined/null
// skipped). readOnly fields are skipped too — they can't replay through `set`
// (validation rejects them), so emitting them would write a broken script line.
// Backend-internal keys (e.g. the array backend's `id`) are never in the schema,
// so they never leak into the script.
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

// Recursively append replay lines: `<path> add ...` per resource item, `<path>
// set ...` for a singleton's one row. Containers recurse into every child.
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
// Renderer — generic over the envelope; never knows which verb ran (#8)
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

// ANSI SGR helpers. Color is opt-in (the Tui line host enables it, cooked-mode
// and pipes stay plain — a renderer concern, open-q #8). InlineRegion.log()
// writes text raw to the tty, so these escapes pass through verbatim; BBCode
// markup would NOT (log() doesn't route through a markup-aware Label).
var ANSI = '\x1b[';
function sgr(code, s) { return ANSI + code + 'm' + s + ANSI + '0m'; }
function ansiBold(s)  { return sgr('1', s); }
function ansiRed(s)   { return sgr('31', s); }
function ansiGreen(s) { return sgr('32', s); }

// Colorize a cell VALUE (never the padding — padding is added by plain length
// afterwards so columns stay aligned). Bools are green/red; everything else
// plain. field carries the normalized schema bag (type/values/...).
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
            // Pad by the PLAIN length so ANSI codes (zero display width) don't
            // skew alignment: colorize the value, then append the spaces.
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

// Render any envelope (table for data verbs, text for prose, errors on failure).
// `color` (opt-in) emits ANSI SGR; default plain for cooked-mode/pipes/tests.
function render(env, color) {
    if (!env) return '';
    if (env.ok) {
        if (env.text !== undefined) return env.text;
        return env.detail ? renderDetail(env, color) : renderTable(env, color);
    }
    return renderErrors(env, color);
}

// ---------------------------------------------------------------------------
// Path resolver (absolute + relative + '.'/'..'); pure, no session state
// ---------------------------------------------------------------------------

// '/a/b' -> { absolute:true, segs:['a','b'] }; ''/'/' -> { absolute:false, segs:[] }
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

// Resolve against root + cwd (cwd = node-path array, cwd[0]===root). Returns the
// full node-path array, or null if a segment is missing. '.', '..', and absolute
// vs relative are all handled here so dispatch reuses it verbatim.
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
// Grammar layer — tokenize, parse a line into (path, verb, args)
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

// Parse a command line against root + cwd. The leading words that are a path are
// walked — '/ip/firewall', 'ip/firewall', '..', '.', or a child's name — then
// the first other word is the verb and the rest are its args. Returns:
//   { path: [..nodes], verb: 'print'|null, args: [..words] }
//   { error: 'no such path: X' }            (missing segment — user error)
// A line with no verb is navigation (the caller cds to `path`).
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

// Split a token on the FIRST '=' (so 'a=b=c' -> {k:'a', v:'b=c'}); null if no '='.
function splitKv(tok) {
    var eq = tok.indexOf('=');
    if (eq === -1) return null;
    return { k: tok.slice(0, eq), v: tok.slice(eq + 1) };
}

// Parse the words after a verb into model opts, or { errors } when one has no meaning
// there: a word that is dropped changes what the line does.
//   add                  -> { params: { field: v } }
//   set/remove <sel> ... -> { selector: '0,2-5'|name, params?: { field: v } }
//                           (`exact` when it was in quotes: one name;
//                           a view passes { ids: [...] } to exec instead —
//                           resolveIds; never produced from a typed line)
//   find <field>=<v> ... -> { where: { field: v } }
//   print [where ..] [detail]
//   import file=<path> | <path>
// A singleton's `set` takes NO selector (the node is one row). A custom verb with a schema
// takes params; one without gets everything: `args`, `rawArgs` (as typed, with the quotes)
// and `params` for the words with a '='.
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
// Completion helpers — verbsFor / commonPrefix / uniqSorted
// ---------------------------------------------------------------------------

// The verbs of a node: the built-in ones of its kind, then its own. One of its own with the
// name of a built-in one is taken instead of that (execVerb).
function verbsFor(node) {
    if (!node) return [];
    var v = node.kind === 'resource'
        ? ['print', 'add', 'set', 'remove', 'find']
        : (node.kind === 'singleton' ? ['print', 'set'] : ['print']);
    // At every level: js belongs to the grammar, export takes the whole subtree, import
    // replays lines from anywhere.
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
// Help renderer — '?' at a node, or 'verb ?' for a verb's usage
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
        // The declaration is the only place that knows what it does.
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
// Public API — cli.tree(def) -> { root, node, exec, ... }
// ---------------------------------------------------------------------------
//
// dispatch/complete/help/prompt are added in rungs 2-4. The session (cwd +
// lastPrintOrder) is closure-held per tree so multiple trees never collide;
// lastPrintOrder is reserved for CRUD selectors (#5).

function createCli(rootDef) {
    var root = buildTree(rootDef).root;
    var session = { cwd: [root], lastPrintOrder: [], lastPrintNode: null, jsMode: false, jsBuffer: '', jsEvaluating: false, color: false };

    function node(pathStr) {
        var p = resolvePath(root, [root], splitPath(pathStr));
        return p ? p[p.length - 1] : null;
    }

    // subscribe(path, cb) -> unsubscribe (open-q "change notification"). A view
    // (TUI/Wui) registers to be told when a node's items change OUT-OF-BAND; the
    // line renderer never subscribes (it is request/response). The fan-out lives
    // here, not in dispatch — a backend's optional onChanged(cb) supplies the
    // push; the framework multiplexes it to every subscriber on that node. If a
    // backend offers no onChanged (array/sql/live — in-band or pull-only), the
    // returned unsubscribe is a harmless no-op: nothing pushes, so nothing fires.
    // (The qobject backend IS push-capable: a NOTIFY signal fires for any write,
    // CLI `set` or direct JS assignment alike, so it surfaces all changes.) cb
    // is invoked with no args — re-read via exec(print) for the fresh state.
    function subscribe(pathStr, cb) {
        if (typeof cb !== 'function') return function () {};
        var n = node(pathStr);
        if (!n) return function () {};
        if (!n._subs) n._subs = [];
        var sub = { call: cb };
        n._subs.push(sub);
        // Lazily bridge the backend's onChanged to this node's fan-out, once.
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
        // A subscriber may unsubscribe, itself or another; one that throws must never break
        // another or the backend.
        n._subs.slice().forEach(function (sub) {
            try { if (sub.call) sub.call(); } catch (e) { /* swallow */ }
        });
    }

    // runVerb wraps execVerb with session bookkeeping: print/find establish
    // lastPrintOrder so a later set/remove can resolve indices (open-q #5).
    function runVerb(n, verbName, opts) {
        var env;
        try {
            // `import` is handled here (not in execVerb like `export`) because it
            // replays lines through `dispatch`, which lives in this closure —
            // execVerb is a free function with no dispatch access.
            if (verbName === 'import') env = doImport(opts);
            else env = execVerb(n, verbName, opts, session);
        } catch (e) {
            // A backend refusal (SQL error, etc.) — never throw past dispatch
            // (design #13). arrayBackend never throws; this guards the SQL/
            // QObject/live backends. Programmer errors threw at tree-build.
            return errEnvelope(null, messageOf(e));
        }
        if (env.ok && (verbName === 'print' || verbName === 'find') && env.items) {
            session.lastPrintOrder = env.items;
            session.lastPrintNode = n;
        }
        return env;
    }

    // replay(text) — the mirror of export: run each non-blank, non-`#`-comment
    // line through dispatchOk. Exported lines carry absolute paths, so replay
    // runs from anywhere and reuses the exact grammar a human would type (one
    // parse path). Failures come from the envelope's `ok` (no text sniffing);
    // accumulate, keep going (design #13). Exposed on the tree as `replay` for
    // JS/round-trip use; the `import` verb reads a file and calls this. Where the user is,
    // in JavaScript mode or not, and what the indices refer to is the same afterwards.
    // An imported script may itself contain `import` lines; the depth cap turns
    // a cycle (a script importing itself) into a failure line, not a hang.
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

    // import verb: `import file=<path>` (RouterOS style) or a bare path arg.
    function doImport(opts) {
        var file = opts && opts.params && opts.params.file;
        if (!file) return errEnvelope(null, "import needs file=<path>");
        var f = new QFile(file);
        if (!f.open(QIODevice.ReadOnly)) return errEnvelope(null, "cannot open '" + file + "'");
        var text = f.readAll().toString();   // QByteArray -> ArrayBuffer -> UTF-8
        f.close();
        return replay(text);
    }

    function exec(pathStr, verbName, opts) {
        var n = node(pathStr);
        if (!n) return errEnvelope(null, 'no such path: ' + pathStr);
        return runVerb(n, verbName, opts);
    }

    function prompt() {
        // JS modal mode carries its own prompt (design #6); '... ' marks a
        // multi-line block still accumulating (repl.isComplete said continue).
        if (session.jsMode) {
            return session.jsBuffer ? '... ' : '[js] ' + pathToString(session.cwd) + '> ';
        }
        return '[cli] ' + pathToString(session.cwd) + '> ';
    }

    // --- `js` verb helpers (design #6: REPL interop) ----------------------
    // `js` is a grammar-layer verb available at every level, NOT a tree node,
    // so it is handled in dispatch before parseLine — the JS payload must cross
    // the tokenizer intact (parseLine would split `js var x = 1` into tokens).
    // Both forms run in the same engine global, so objects the embedding script
    // (or a prior js line) created are visible, and a script that `require`s the
    // tree can drive it programmatically — the RouterOS-:put DSL replacement.
    function firstToken(raw) {
        var i = 0;
        while (i < raw.length && isWs(raw.charAt(i))) i++;
        var start = i;
        while (i < raw.length && !isWs(raw.charAt(i))) i++;
        return raw.slice(start, i);
    }
    // The text after the first whitespace-delimited token, leading separator ws
    // consumed but the rest preserved verbatim (internal spacing is the JS's).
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

    // `js <code>` — one-shot eval; bare `js` enters modal JS mode. Returns
    // { ok, text } so replay can account failures without sniffing the text
    // (an eval RESULT that happens to start with "failure" stays ok:true).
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

    // A line typed while already in JS modal mode: accumulate until the buffer
    // is a complete snippet (repl.isComplete — a delimiter-balance scan, so it
    // only continues unclosed braces/parens/brackets, like the cooked REPL),
    // then eval the whole block. '.exit' leaves the mode.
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
            // Reentrancy guard: a tree.dispatch() the JS calls during this eval
            // must reach the CLI, not jsModeLine (see dispatch).
            session.jsEvaluating = true;
            try { return { ok: true, text: repl.evaluate(src) }; }
            catch (e) { return { ok: false, text: 'failure — ' + (e && e.message ? e.message : String(e)) }; }
            finally { session.jsEvaluating = false; }
        }
        return { ok: true, text: '' };   // continuation — prompt flips to '... '
    }

    // dispatchOk(line) -> { ok, text }: the typed core dispatch renders from.
    // replay reads `ok` directly, so failure accounting doesn't sniff rendered
    // text for a 'failure' prefix (which a legitimate output could start with,
    // and a renderer wording change would silently break).
    function dispatchOk(line) {
        var raw = String(line == null ? '' : line);

        // JS modal mode: every line is JavaScript until '.exit' (design #6).
        // Skip while a modal eval is in flight: a recursive tree.dispatch() the
        // JS calls (e.g. the script drives the CLI from js mode) must route to
        // CLI semantics, not be re-swallowed as a js line (jsModeLine guards
        // the same way around repl.evaluate).
        if (session.jsMode && !session.jsEvaluating) {
            return jsModeLine(raw);
        }

        // `js` verb — handled before parseLine so the JS payload survives
        // tokenization intact (see jsVerb). It is a GLOBAL command (runs in the
        // one shared engine, not scoped to any CLI path), so it is only valid as
        // the first token: a path prefix would be semantically inert, so
        // `interface js` is deliberately NOT accepted (it falls through to a
        // normal 'unknown verb'). Completion mirrors this — js is offered only at
        // first-token position (see complete()).
        if (firstToken(raw) === 'js') {
            return jsVerb(raw);
        }

        var p = parseLine(raw, root, session.cwd);
        if (p.error) return { ok: false, text: 'failure — ' + p.error };
        // A trailing '?' token requests help: a bare '?' explains the current
        // node; 'verb ?' explains that verb. Help never changes cwd.
        var wantsHelp = false;
        if (p.verb === '?') { wantsHelp = true; p.verb = null; }
        else if (p.args.length && p.args[p.args.length - 1].raw === '?') wantsHelp = true;
        if (wantsHelp) {
            return { ok: true, text: helpText(p.path[p.path.length - 1], p.verb) };
        }
        if (!p.verb) {
            session.cwd = p.path;   // navigation: cd, no output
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

    // dispatch(line) -> rendered string (peer of repl.evaluate). A bare path
    // with no verb navigates (silent cd); a verb executes against the resolved
    // node and the result is rendered. dispatch never throws at a user —
    // unknown path/verb render as 'failure — ...' (open-q #13). What a verb has to
    // say only later goes to `later(text)`, or to the console.
    function dispatch(line, later) {
        var out = dispatchOk(line);
        if (out.pending) out.pending.then(function (end) {
            if (end.text) (later || console.log)(end.text);
        });
        return out.text;
    }

    // help(line) -> text for the node (and verb, if given) at the line's path.
    function help(line) {
        var p = parseLine(line, root, session.cwd);
        if (p.error) return 'failure — ' + p.error;
        return helpText(p.path[p.path.length - 1], p.verb);
    }

    // complete(line, cursor) -> { start, prefix, common, candidates }, mirroring
    // repl.complete so the same cooked-mode/Tui hosts drive it. Completes child
    // names + verbs in path/verb position; the segment after the last '/' is the
    // prefix. Arg-position completion (after a verb) is deferred with the CRUD
    // verbs. Unlike repl.complete, a bare Tab at a node DOES list candidates
    // (that is the CLI's '?' equivalent).
    function complete(line, cursor) {
        // In JS modal mode, delegate to the REPL's own completer (design #6):
        // it walks the engine global / wrapped Qt meta-objects, not the CLI
        // tree. Returns the same { start, prefix, common, candidates } shape.
        if (session.jsMode && typeof repl !== 'undefined' && repl.complete) {
            return repl.complete(line, cursor);
        }
        if (cursor < 0) cursor = 0;
        if (cursor > line.length) cursor = line.length;
        // One-shot `js <expr>`: everything past the `js ` token is JavaScript, so
        // delegate to repl.complete (exactly as modal js mode does) with offsets
        // shifted past the prefix — `js Sys.<TAB>` completes Sys's members. Only
        // once a separator follows `js` (char before the payload is whitespace);
        // the cursor still inside the `js` token itself falls through so the verb
        // name completes normally.
        if (firstToken(line) === 'js' && typeof repl !== 'undefined' && repl.complete) {
            var off = 0;
            while (off < line.length && isWs(line.charAt(off))) off++;    // leading ws
            while (off < line.length && !isWs(line.charAt(off))) off++;   // the 'js' token
            while (off < line.length && isWs(line.charAt(off))) off++;    // ws after js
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

        // In slash token style (`/a/b`, `a/b`) a container child completes
        // with a trailing '/' so Tab keeps drilling into the subtree (shell
        // dir-style) instead of a space that ends path navigation.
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
            // `js` is a global first-token-only command (see dispatchOk) — offer
            // it only when the cursor is on the very first token with no path
            // prefix, so Tab never proposes the invalid `interface js`.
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

    // setColor(bool) — enable ANSI-colored dispatch output (header bold, bool
    // green/red, failures red). Off by default so cooked-mode/pipes/tests stay
    // plain; the Tui line host turns it on (its output always lands on a TTY).
    function setColor(on) { session.color = !!on; }

    // --- modal TUI launched from a verb (plans/done/019-tui-from-repl.md, cli edition) --
    //
    // A verb runs synchronously inside dispatch, so it cannot take the terminal
    // itself: the front-end owns it and is mid-dispatch. Instead a verb calls
    // core.openModal(url, props) and gets a Promise; the registered front-end
    // handler swaps its own prompt for a fullscreen document once the dispatch
    // has unwound, and settles the Promise with the document's done(result).
    // This is the exact mechanism TuiHost gives the REPL, minus the C++: the
    // deferral lives in the handler (see lib/cli-tui.qml), not here.
    //
    // A host with no modal support (one-shot CLI, cooked-mode reader) registers
    // nothing, and openModal rejects — so a verb has one code path and reports
    // the refusal like any other error.
    var modalHandler = null;

    // setModalHandler(fn) — fn(url, props, settle, fail); null unregisters.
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
        // The typed form dispatch() renders from. A host that needs the success
        // bit (a one-shot CLI deriving its exit code) must read `ok` — sniffing
        // the rendered text for a 'failure' prefix breaks on a legitimate output
        // that starts with it, and on any renderer wording change.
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

// runTui(core) — launch the step-5 Tui line front-end (lib/cli-tui.qml) over a
// CLI core (the object cli.tree() returns). Reuses Qt's own loader builtins
// (Qt.createComponent / createObject) — the same "modal, then resume" wiring the
// tui-dialog example uses — so no binding is needed: the InlineRegion seizes the
// terminal and the qorejs event loop drives it until Ctrl-D/Ctrl-C (Qt.quit()).
// Returns the created region object (or throws if the component fails to load).
// qorejs-only in practice (needs a real TTY); __dirname resolves cli-tui.qml
// beside this module regardless of the caller's CWD.
function runTui(core) {
    if (typeof Qt === 'undefined')
        throw new Error('cli.runTui needs a QML host (Qt global) — run under qorejs');
    var url = besideUrl('cli-tui.qml');
    var comp = Qt.createComponent(url);
    // QQmlComponent.Status: Null=0 Ready=1 Loading=2 Error=3. A local file URL
    // loads synchronously, so anything but Ready here is a hard failure (the
    // `Component` enum global isn't exposed in plain JS — compare the int).
    if (comp.status !== 1)
        throw new Error('cli.runTui: ' + comp.errorString());
    // The Tui host always renders to a TTY -> enable ANSI-colored output.
    if (typeof core.setColor === 'function') core.setColor(true);
    var region = comp.createObject(null, { core: core });
    if (region === null)
        throw new Error('cli.runTui: failed to instantiate ' + url);

    // Pin the event loop open. The InlineRegion owns stdin in raw mode and quits
    // via Qt.quit() (Ctrl-D/Ctrl-C), but it holds no EventTracker refcount — so
    // once this script's top level finishes, the idle auto-quit (quirk #5) would
    // tear the loop down ~5 ms later, before any keystroke is handled. The C++
    // REPL host calls tracker.disableAutoQuit(); from JS the equivalent is a
    // never-firing repeating timer, which keeps the async refcount above zero
    // for the process lifetime (Qt.quit() force-quits regardless).
    if (typeof setInterval === 'function')
        setInterval(function () {}, 0x7fffffff);
    return region;
}

// runView(core, pathStr?, opts?) — launch the step-6 schema-driven TUI projection
// (lib/cli-view.qml), the second front-end over the CLI core after runTui (the
// line host). Where runTui is a 1-row InlineRegion driving prompt/dispatch/
// complete (request/response, never subscribes), runView is a fullscreen Screen
// walking the WHOLE command tree: a Tui.Tree of containers on the left, a live
// Tui.Table of the selected resource/singleton on the right (rows = exec('print'),
// columns from node.schema, refreshed via core.subscribe), and modal forms for
// `set`/`add`. One model, projected — no line grammar.
//
// pathStr (optional) deep-links the right pane at launch (absolute path; default
// root — the Tree starts expanded). opts.pollMs (optional) adds a refresh Timer
// for pull-only backends (array/sql/live have no onChanged, so subscribe never
// fires; a poll re-reads). Default 0 = push (qobject NOTIFY) + manual `r` only,
// which avoids the cursor-jump a poll causes on model reassignment. Same
// createComponent/createObject/setColor/setInterval-pin shape as runTui.
function runView(core, pathStr, opts) {
    if (typeof Qt === 'undefined')
        throw new Error('cli.runView needs a QML host (Qt global) — run under qorejs');
    var url = besideUrl('cli-view.qml');
    var comp = Qt.createComponent(url);
    if (comp.status !== 1)   // Ready=1 (see runTui)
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
        setInterval(function () {}, 0x7fffffff);   // pin the loop (quirk #5)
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
