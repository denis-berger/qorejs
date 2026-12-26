// lib/cli.js — hierarchical CLI framework (RouterOS-style modal command tree)
//
// A pure-JS peer to lib/test.js: a UI-agnostic model of a command tree that a
// line CLI, a schema-driven TUI, and (later) a Wui admin page all project from
// one declaration. See plans/018-hierarchical-cli.md (design-complete).
//
// Three layers (the split is load-bearing for the projections — §Core model):
//   1. Model   — tree + schemas + backends; verbs return a structured envelope,
//                never formatted text. Reached via tree.exec(path, verb, opts).
//   2. Grammar — line parsing (paths, verbs, selectors, param=value), completion,
//                ?-help. Turns a line into a model call. (dispatch/complete/help)
//   3. Renderer— turns an envelope into output (text table / detail / errors).
//
// Status: EXPLORER + CRUD slices (sequencing steps 1–2) + the `js` modal verb
// (step 4, REPL interop — design #6) LANDED — tree, navigation, print, table
// renderer, completion, help over the Array backend, add/set/remove/find with
// selector grammar + schema validation, and `js` (one-shot + modal JS eval over
// the global `repl`) + `export` (replayable command script) + `import` (its
// mirror — replays an exported script, closing the round-trip). The SQL backend
// (step 3a — cli.sql over QSqlDatabase) LANDED; runVerb now catches backend
// throws so a SQL error renders as a failure envelope (design #13). The QObject
// backend (step 3b — cli.qobject, a LIVE view of one QObject via
// repl.schemaOf reflection) LANDED; singleton nodes gained `set` (no selector)
// + export. The live-system backend (step 3c — cli.live, a view over a function
// returning fresh OS state each call, natural-key id) LANDED, closing step 3.
// Change notification LANDED: a backend's optional onChanged(cb) pushes
// out-of-band item changes to a view (the qobject backend connects each NOTIFY
// signal — firing for a CLI `set` OR a direct JS write — and core.subscribe
// multiplexes it to every subscriber on a node). The line renderer never
// subscribes. The schema-driven TUI projection (step 6) LANDED: cli.runView
// loads lib/cli-view.qml — a fullscreen tree+table+form projection over the
// model (no line grammar), live-refreshed via subscribe. Remaining: only the
// Wui projection.
// Three additions came from hosting a real tool on this (examples/rtt-cli.js,
// plans/023-rtt-cli.md): cli.container({children, verbs}) — a verb-bearing ROOT that
// keeps sub-nodes (a plain object still means a bare container); a `help` string
// on cli.verb, so `<verb> ?` answers from the declaration; and a public
// dispatchOk, so a one-shot host derives its exit code from the envelope's `ok`
// rather than sniffing rendered text. The seams here are shaped so they slot in without reshaping
// the model/grammar/renderer boundary.
//
// ES5 only — V4 (Qt 6.8) has no async/await (quirk #2), no object spread (quirk
// #37; use Object.assign), no globalThis (quirk #32). Matches lib/test.js style.
// No quoting in the v1 tokenizer: whitespace + '/' + first-'=' split only.

// ---------------------------------------------------------------------------
// Schema layer (open-q #3: terse-with-normalization)
// ---------------------------------------------------------------------------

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
    if (!FIELD_TYPES[bag.type]) {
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
// (design #1: where/find = filter over list()).
function arrayBackend(items) {
    var data = [];
    var nextId = 1;
    var init = (items && items.length !== undefined) ? items : [];
    for (var i = 0; i < init.length; i++) {
        var it = Object.assign({}, init[i]);
        if (it.id === undefined) it.id = nextId++;
        else if (typeof it.id === 'number' && it.id >= nextId) nextId = it.id + 1;
        data.push(it);
    }
    function indexOf(id) {
        for (var i = 0; i < data.length; i++) {
            if (String(data[i].id) === String(id)) return i;
        }
        return -1;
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
        add: function (props) {
            var it = Object.assign({}, props);
            if (it.id === undefined) it.id = nextId++;
            data.push(it);
            return it.id;
        },
        update: function (id, patch) {
            var i = indexOf(id);
            if (i < 0) return null;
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
// arrayBackend produces. Only bound `?` values ever carry CLI input; `table` +
// `key` are interpolated from the trusted tree declaration (same trust line as
// arrayBackend's caller — the embedder, not the admin at the prompt).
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
    function decorate(row) {
        if (!row) return row;
        for (var i = 0; i < boolCols.length; i++) {
            var v = row[boolCols[i]];
            if (v === null || v === undefined || typeof v === 'boolean') continue;
            var b = parseBool(v);
            if (b !== null) row[boolCols[i]] = b;
        }
        if (row[key] !== undefined) row.id = row[key];
        return row;
    }
    function getRow(id) {
        var q = newQuery();
        q.prepare('SELECT * FROM ' + table + ' WHERE ' + key + ' = ?');
        q.bindValue(0, id);
        if (!q.exec()) fail(q);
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
            var q = newQuery();
            // ORDER BY pins row order: without it the engine may shuffle rows
            // between runs, churning export line order (index selectors are
            // immune — they resolve via the session's lastPrintOrder).
            if (!q.exec('SELECT * FROM ' + table + ' ORDER BY ' + key)) fail(q);
            var out = [];
            while (q.next()) out.push(decorate(q.record()));
            q.finish();
            return out;
        },
        get: getRow,
        add: function (props) {
            var cols = Object.keys(props);
            if (!cols.length) throw new Error(table + ': add needs at least one field');
            var ph = [];
            for (var i = 0; i < cols.length; i++) ph.push('?');
            var q = newQuery();
            q.prepare('INSERT INTO ' + table + ' (' + cols.join(', ') + ') VALUES (' + ph.join(', ') + ')');
            for (var j = 0; j < cols.length; j++) q.bindValue(j, props[cols[j]]);
            if (!q.exec()) fail(q);
            var id = props[key] !== undefined ? props[key] : q.lastInsertId();
            q.finish();
            return id;
        },
        update: function (id, patch) {
            var cols = Object.keys(patch);
            if (!cols.length) return getRow(id);
            var sets = [];
            for (var i = 0; i < cols.length; i++) sets.push(cols[i] + ' = ?');
            var q = newQuery();
            q.prepare('UPDATE ' + table + ' SET ' + sets.join(', ') + ' WHERE ' + key + ' = ?');
            for (var j = 0; j < cols.length; j++) q.bindValue(j, patch[cols[j]]);
            q.bindValue(cols.length, id);
            if (!q.exec()) fail(q);
            q.finish();
            return getRow(patch[key] !== undefined ? patch[key] : id);
        },
        remove: function (id) {
            var existing = getRow(id);
            var q = newQuery();
            q.prepare('DELETE FROM ' + table + ' WHERE ' + key + ' = ?');
            q.bindValue(0, id);
            if (!q.exec()) fail(q);
            q.finish();
            return existing;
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
    function schema() {
        // repl.schemaOf returns the declaration-object form normalizeSchema
        // consumes; a non-Qt obj yields {} (no fields). QObject::objectName is
        // inherited noise on every node (it would leak into every print/export);
        // an embedder who wants it declares it in the node schema (node wins).
        var s = (typeof repl !== 'undefined' && repl.schemaOf) ? repl.schemaOf(obj) : {};
        if (s && s.objectName) delete s.objectName;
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
        // schema() is the source of which props to expose; reading obj[name]
        // live each call is what makes this a view, not a copy.
        var s = schema();
        var fields = Object.keys(s);
        for (var i = 0; i < fields.length; i++) {
            var k = fields[i];
            try { row[k] = readEnum(s[k], obj[k]); } catch (e) { row[k] = undefined; }
        }
        return row;
    }
    return {
        schema: schema,
        list: function () { return [snapshot()]; },
        get: function (id) { return snapshot(); },
        update: function (id, patch) {
            var s = schema();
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
            var s = schema();
            var seen = {};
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
// Read-only by default: add/remove always throw ("live backend is read-only"),
// and so does `set` unless opts.update(id, patch) is supplied (e.g. a writable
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
        for (var i = 0; i < items.length; i++) {
            var it = items[i];
            if (it && it.id === undefined && it[key] !== undefined) it.id = it[key];
        }
        return items;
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
        add: function () { throw new Error('live backend is read-only'); },
        remove: function () { throw new Error('live backend is read-only'); }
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
    return node;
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
// value (string/undefined) is wrapped so simple verbs need not know the shape.
function execCustomVerb(node, verbName, opts, session) {
    if (!node.customVerbs) return null;
    for (var i = 0; i < node.customVerbs.length; i++) {
        var cv = node.customVerbs[i];
        if (cv.name !== verbName) continue;
        if (cv.schema) {
            var params = Object.assign({}, opts.params || {});
            var errs = validateParams(cv.schema, params);
            if (errs.length) return { ok: false, errors: errs };
            opts = Object.assign({}, opts, { params: applyDefaults(cv.schema, params) });
        }
        var out;
        try { out = cv.run(node, opts, session); }
        catch (e) { return errEnvelope(null, (e && e.message) ? e.message : String(e)); }
        if (out && typeof out === 'object' && typeof out.ok === 'boolean') return out;
        return { ok: true, text: out === undefined ? '' : String(out) };
    }
    return null;
}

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

function matchWhere(item, where) {
    var keys = Object.keys(where);
    for (var i = 0; i < keys.length; i++) {
        var k = keys[i];
        // CLI values arrive as strings; coerce both sides so 'running=true'
        // matches a boolean true and 'port=22' matches a number 22.
        if (String(item[k]) !== String(where[k])) return false;
    }
    return true;
}

function filterItems(items, where) {
    if (!where) return items;
    var out = [];
    for (var i = 0; i < items.length; i++) {
        if (matchWhere(items[i], where)) out.push(items[i]);
    }
    return out;
}

function execPrint(node, opts) {
    var items = filterItems(node.backend.list(), opts.where);
    return { ok: true, items: items, schema: node.schema };
}

// find == print where <expr>: a filtered list that also establishes
// lastPrintOrder (runVerb), so its indices feed a later set/remove.
function execFind(node, opts) {
    var items = filterItems(node.backend.list(), opts.where);
    return { ok: true, items: items, schema: node.schema };
}

function execPrintContainer(node /*, opts */) {
    var items = [];
    var keys = Object.keys(node.children || {});
    for (var i = 0; i < keys.length; i++) items.push({ name: keys[i] });
    return { ok: true, items: items, schema: [{ name: 'name', type: 'string' }] };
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

// Coerce a CLI string value to the field's type. Returns {value} or {error}.
function coerceValue(field, raw) {
    var t = field.type;
    if (t === 'int') {
        var n = parseInt(raw, 10);
        if (isNaN(n)) return { error: "'" + raw + "' is not an int" };
        return { value: n };
    }
    if (t === 'float') {
        var f = parseFloat(raw);
        if (isNaN(f)) return { error: "'" + raw + "' is not a number" };
        return { value: f };
    }
    if (t === 'bool') {
        var b = parseBool(raw);
        if (b === null) return { error: "'" + raw + "' is not a bool (true/false)" };
        return { value: b };
    }
    return { value: raw };  // string / enum (enum validated against values below)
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
        var c = coerceValue(field, params[k]);
        if (c.error) { errs.push({ field: k, msg: c.error }); continue; }
        params[k] = c.value;
        if (field.type === 'enum' && field.values.indexOf(c.value) === -1) {
            errs.push({ field: k, msg: "'" + c.value + "' not in {" + field.values.join(', ') + '}' });
            continue;
        }
        if ((field.type === 'int' || field.type === 'float')) {
            if (field.min !== undefined && c.value < field.min) {
                errs.push({ field: k, msg: c.value + ' below min ' + field.min });
            }
            if (field.max !== undefined && c.value > field.max) {
                errs.push({ field: k, msg: c.value + ' above max ' + field.max });
            }
        }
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
// bare name (matched against the current list by nameField). Returns
// { items:[...], errors:[...] }; items de-duped by id, order preserved.
function resolveSelector(lastPrintOrder, currentList, selectorStr, nameField) {
    var items = [];
    var errors = [];
    var seen = {};
    function push(item) {
        var key = String(item.id);
        if (!seen[key]) { seen[key] = 1; items.push(item); }
    }
    var parts = String(selectorStr || '').split(',');
    for (var p = 0; p < parts.length; p++) {
        var part = parts[p].trim();
        if (!part) continue;
        var dash = part.split('-');
        if (dash.length === 2 && isDigits(dash[0]) && isDigits(dash[1])) {
            if (!lastPrintOrder.length) {
                errors.push({ msg: 'no prior print — print or find first' });
            } else {
                var lo = parseInt(dash[0], 10), hi = parseInt(dash[1], 10);
                for (var idx = lo; idx <= hi; idx++) {
                    if (idx < 0 || idx >= lastPrintOrder.length) {
                        errors.push({ msg: 'index ' + idx + ' out of range' });
                    } else {
                        push(lastPrintOrder[idx]);
                    }
                }
            }
        } else if (isDigits(part)) {
            if (!lastPrintOrder.length) {
                errors.push({ msg: 'no prior print — print or find first' });
            } else {
                var i = parseInt(part, 10);
                if (i < 0 || i >= lastPrintOrder.length) {
                    errors.push({ msg: 'index ' + i + ' out of range' });
                } else {
                    push(lastPrintOrder[i]);
                }
            }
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
    var seen = {};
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
    return resolveSelector(order, node.backend.list(), opts.selector, node.nameField);
}

function execSet(node, opts, session) {
    var sel = resolveTargets(node, opts, session);
    if (sel.errors.length) return { ok: false, errors: sel.errors };
    if (!sel.items.length) return { ok: false, errors: [{ msg: 'no items match selector' }] };
    var patch = Object.assign({}, opts.params || {});
    var errs = validateParams(node.schema, patch, { update: true });
    if (errs.length) return { ok: false, errors: errs };
    var updated = [];
    for (var i = 0; i < sel.items.length; i++) {
        var u = node.backend.update(sel.items[i].id, patch);
        if (u) updated.push(u);
    }
    return { ok: true, items: updated, schema: node.schema };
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
    var removed = [];
    for (var i = 0; i < sel.items.length; i++) {
        var r = node.backend.remove(sel.items[i].id);
        if (r) removed.push(r);
    }
    return { ok: true, items: removed, schema: node.schema };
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

// One field=value token. Booleans -> true/false (parseBool round-trips them);
// everything else stringified. The grammar tokenizer has no quoting, so a
// value containing whitespace cannot round-trip through dispatch — such fields
// export verbatim and the admin must fix them by hand (a known limitation
// shared with add/set input).
function exportValue(v) {
    if (typeof v === 'boolean') return v ? 'true' : 'false';
    return String(v);
}

// field=value tokens for the schema fields present on an item (undefined/null
// skipped). readOnly fields are skipped too — they can't replay through `set`
// (validation rejects them), so emitting them would write a broken script line.
// Backend-internal keys (e.g. the array backend's `id`) are never in the schema,
// so they never leak into the script. A value with a line break is left out, its field
// named in `skipped`: the rest of it would be a command of its own, `js` included.
function exportKvs(schema, item, skipped) {
    var parts = [];
    for (var i = 0; i < schema.length; i++) {
        var field = schema[i];
        if (field.readOnly) continue;
        var f = field.name;
        var v = item[f];
        if (v === undefined || v === null) continue;
        var text = exportValue(v);
        if (/[\r\n]/.test(text)) { skipped.push(f); continue; }
        parts.push(f + '=' + text);
    }
    return parts;
}

// Recursively append replay lines: `<path> add ...` per resource item, `<path>
// set ...` for a singleton's one row. Containers recurse into every child.
function exportNode(node, lines) {
    function note(path, skipped) {
        if (skipped.length)
            lines.push('# ' + path + ': left out of the next line, a line break in: ' + skipped.join(' '));
    }
    if (node.kind === 'container') {
        var keys = Object.keys(node.children || {});
        for (var i = 0; i < keys.length; i++) exportNode(node.children[keys[i]], lines);
    } else if (node.kind === 'resource') {
        var path = nodePath(node);
        var items = node.backend.list();
        for (var j = 0; j < items.length; j++) {
            var skipped = [];
            var kvs = exportKvs(node.schema, items[j], skipped);
            note(path, skipped);
            lines.push(path + ' add' + (kvs.length ? ' ' + kvs.join(' ') : ''));
        }
    } else if (node.kind === 'singleton') {
        var spath = nodePath(node);
        var sitems = node.backend.list();
        if (sitems.length) {
            var sskipped = [];
            var skvs = exportKvs(node.schema, sitems[0], sskipped);
            note(spath, sskipped);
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

function renderValue(v) {
    if (v === undefined || v === null) return '';
    if (typeof v === 'boolean') return v ? 'true' : 'false';
    return String(v);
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

function padRight(s, n) {
    s = String(s);
    if (s.length >= n) return s;
    return s + ' '.repeat(n - s.length);
}

function columnWidths(schema, items) {
    var widths = [];
    for (var c = 0; c < schema.length; c++) widths[c] = schema[c].name.length;
    for (var i = 0; i < items.length; i++) {
        for (var c = 0; c < schema.length; c++) {
            var w = renderValue(items[i][schema[c].name]).length;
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
            row += val + ' '.repeat(Math.max(0, widths[c2] - plain.length));
        }
        lines.push(row);
    }
    return lines.join('\n');
}

function renderErrors(env, color) {
    if (!env || !env.errors || !env.errors.length) return '(no output)';
    var lines = [];
    for (var i = 0; i < env.errors.length; i++) {
        var e = env.errors[i];
        var line = 'failure';
        if (e.field) line += ': ' + e.field;
        line += ' — ' + e.msg;
        lines.push(color ? ansiRed(line) : line);
    }
    return lines.join('\n');
}

// Render any envelope (table for data verbs, text for prose, errors on failure).
// `color` (opt-in) emits ANSI SGR; default plain for cooked-mode/pipes/tests.
function render(env, color) {
    if (!env) return '';
    if (env.ok) {
        if (env.text !== undefined) return env.text;
        return renderTable(env, color);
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

// Whitespace split (no regex — the grammar is spaces/tabs/newlines only).
function splitTokens(line) {
    var out = [];
    var cur = '';
    for (var i = 0; i < line.length; i++) {
        var ch = line.charAt(i);
        if (ch === ' ' || ch === '\t' || ch === '\n') {
            if (cur) { out.push(cur); cur = ''; }
        } else {
            cur += ch;
        }
    }
    if (cur) out.push(cur);
    return out;
}

// Parse a command line against root + cwd. Walks leading path tokens — an
// absolute token starting with '/' (may carry multiple segments like
// '/ip/firewall'), a standalone '..' or '.', or a bare child name — then the
// first non-path token is the verb and the rest are its args. Returns:
//   { path: [..nodes], verb: 'print'|null, args: [..] }
//   { error: 'no such path: X' }            (missing segment — user error)
// A line with no verb is navigation (the caller cds to `path`).
function parseLine(line, root, cwd) {
    if (!line) return { path: cwd.slice(), verb: null, args: [] };
    var tokens = splitTokens(line);
    var work = cwd.slice();
    var i = 0;
    while (i < tokens.length) {
        var tok = tokens[i];
        if (i === 0 && tok.charAt(0) === '/') {
            var resolved = resolvePath(root, [root], splitPath(tok));
            if (!resolved) return { error: 'no such path: ' + tok };
            work = resolved;
            i++;
            continue;
        }
        if (tok === '..') { if (work.length > 1) work.pop(); i++; continue; }
        if (tok === '.') { i++; continue; }
        var child = childOf(work[work.length - 1], tok);
        if (child) {
            work.push(child);
            i++;
            continue;
        }
        break;  // not a path token -> verb
    }
    var verb = null;
    var args = [];
    if (i < tokens.length) {
        verb = tokens[i];
        args = tokens.slice(i + 1);
    }
    return { path: work, verb: verb, args: args };
}

// Split a token on the FIRST '=' (so 'a=b=c' -> {k:'a', v:'b=c'}); null if no '='.
function splitKv(tok) {
    var eq = tok.indexOf('=');
    if (eq === -1) return null;
    return { k: tok.slice(0, eq), v: tok.slice(eq + 1) };
}

// Parse verb args into model opts, verb-aware:
//   add                  -> { params: { field: v } }
//   set/remove <sel> ... -> { selector: '0,2-5'|name, params?: { field: v } }
//                           (a view passes { ids: [...] } to exec instead —
//                           resolveIds; never produced from a typed line)
//   find <field>=<v> ... -> { where: { field: v } }
//   print [where ..] [detail]
// `node` is the resolved target node (or null at the few non-node call sites):
// a singleton's `set` takes NO selector (the node is one row), so all args are
// field=value params. Resources still grab args[0] as the selector.
function parseArgs(verb, args, node) {
    var opts = {};
    var i = 0;
    var singletonSet = node && node.kind === 'singleton' && verb === 'set';
    if ((verb === 'set' || verb === 'remove') && !singletonSet) {
        if (args.length) opts.selector = args[0];
        i = 1;
    }
    if (verb === 'add' || verb === 'set') {
        var params = {};
        for (; i < args.length; i++) {
            var kv = splitKv(args[i]);
            if (kv) params[kv.k] = kv.v;
        }
        if (Object.keys(params).length) opts.params = params;
    } else if (verb === 'find') {
        var where = {};
        for (; i < args.length; i++) {
            var kv2 = splitKv(args[i]);
            if (kv2) where[kv2.k] = kv2.v;
        }
        if (Object.keys(where).length) opts.where = where;
    } else if (verb === 'print') {
        for (; i < args.length; i++) {
            if (args[i] === 'where') {
                var pw = {};
                i++;
                while (i < args.length) {
                    var kv3 = splitKv(args[i]);
                    if (!kv3) break;
                    pw[kv3.k] = kv3.v;
                    i++;
                }
                opts.where = pw;
                break;
            } else if (args[i] === 'detail' || args[i] === 'detail-only') {
                opts.detail = true;
            }
        }
    } else {
        // Custom verb (not a builtin): hand the raw args through untouched so
        // the handler parses its own grammar. Also expose a params bag for the
        // common field=value shape.
        opts.args = args.slice();
        var cp = {};
        for (; i < args.length; i++) {
            var kv4 = splitKv(args[i]);
            if (kv4) cp[kv4.k] = kv4.v;
        }
        if (Object.keys(cp).length) opts.params = cp;
    }
    return opts;
}

// ---------------------------------------------------------------------------
// Completion helpers — verbsFor / commonPrefix / uniqSorted
// ---------------------------------------------------------------------------

// Synthesized verbs available at a node. Explorer: 'print' everywhere; CRUD
// verbs (add/set/remove/find/enable/disable/export) slot in here later, and any
// custom verbs declared on the node.
// Synthesized verbs available at a node by kind. Container: print only.
// Singleton: print + set (the one-row node — no selector). Resource: print +
// CRUD (add/set/remove/find). enable/disable are deferred (need an enabled-field
// convention). Custom verbs append.
function verbsFor(node) {
    if (!node) return [];
    var v = node.kind === 'resource'
        ? ['print', 'add', 'set', 'remove', 'find']
        : (node.kind === 'singleton' ? ['print', 'set'] : ['print']);
    // `js` is a grammar-layer verb available at every level (design #6), not a
    // tree node — surface it in completion/help regardless of node kind.
    v.push('js');
    // export/import work at every level too (export recurses into a container's
    // subtree; import replays absolute-path lines from anywhere).
    v.push('export');
    v.push('import');
    if (node.customVerbs) {
        for (var i = 0; i < node.customVerbs.length; i++) v.push(node.customVerbs[i].name);
    }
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
    var seen = {};
    var out = [];
    for (var i = 0; i < arr.length; i++) {
        if (!seen[arr[i]]) { seen[arr[i]] = 1; out.push(arr[i]); }
    }
    return out.sort();
}

// ---------------------------------------------------------------------------
// Help renderer — '?' at a node, or 'verb ?' for a verb's usage
// ---------------------------------------------------------------------------

function helpText(node, verb) {
    if (verb) {
        if (verb === 'print') {
            return 'print — list items\n' +
                   '  print [where <field>=<value> ...] [detail]';
        }
        if (verb === 'add') {
            return 'add — create an item\n  add <field>=<value> ...';
        }
        if (verb === 'set') {
            return 'set — update item(s)\n  set <selector> <field>=<value> ...';
        }
        if (verb === 'remove') {
            return 'remove — delete item(s)\n  remove <selector>';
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
        // A custom verb's own help (cli.verb(name, run, params, help)) — the
        // declaration is the only place that knows what it does, so `probe ?`
        // answers from there rather than falling through to the builtin table.
        if (node && node.customVerbs) {
            for (var cv = 0; cv < node.customVerbs.length; cv++) {
                if (node.customVerbs[cv].name === verb) {
                    return node.customVerbs[cv].help || ("no help for '" + verb + "'");
                }
            }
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
        n._subs.push(cb);
        // Lazily bridge the backend's onChanged to this node's fan-out, once.
        if (!n._onChangedWired && n.backend && typeof n.backend.onChanged === 'function') {
            n._onChangedWired = true;
            n._onChangedUnsub = n.backend.onChanged(function () { fireSubs(n); });
        }
        return function () {
            if (!n._subs) return;
            var i = n._subs.indexOf(cb);
            if (i >= 0) n._subs.splice(i, 1);
        };
    }

    function fireSubs(n) {
        if (!n._subs) return;
        // A subscriber throwing must never break another or the backend.
        for (var i = 0; i < n._subs.length; i++) {
            try { n._subs[i](); } catch (e) { /* swallow */ }
        }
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
            return errEnvelope(null, (e && e.message) ? e.message : String(e));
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
    // JS/round-trip use; the `import` verb reads a file and calls this.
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
        try {
            var lines = String(text == null ? '' : text).split('\n');
            var errors = [];
            var ran = 0;
            for (var i = 0; i < lines.length; i++) {
                var line = lines[i].replace(/^\s+|\s+$/g, '');
                if (!line || line.charAt(0) === '#') continue;
                var out = dispatchOk(line);
                ran++;
                if (!out.ok) {
                    errors.push({ msg: line + '  ->  ' + out.text });
                }
            }
            var summary = 'imported ' + (ran - errors.length) + '/' + ran + ' command(s)';
            return errors.length
                ? { ok: false, errors: errors, text: summary }
                : { ok: true, text: summary };
        } finally {
            replayDepth--;
        }
    }

    // import verb: `import file=<path>` (RouterOS style) or a bare path arg.
    function doImport(opts) {
        var file = (opts.params && opts.params.file) ||
                   (opts.args && opts.args[0] && opts.args[0].indexOf('=') === -1 ? opts.args[0] : null);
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
    function isWs(ch) { return ch === ' ' || ch === '\t' || ch === '\n'; }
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
        else if (p.args.length && p.args[p.args.length - 1] === '?') {
            wantsHelp = true;
            p.args = p.args.slice(0, p.args.length - 1);
        }
        if (wantsHelp) {
            return { ok: true, text: helpText(p.path[p.path.length - 1], p.verb) };
        }
        if (!p.verb) {
            session.cwd = p.path;   // navigation: cd, no output
            return { ok: true, text: '' };
        }
        var n = p.path[p.path.length - 1];
        var env = runVerb(n, p.verb, parseArgs(p.verb, p.args, n));
        return { ok: env.ok !== false, text: render(env, session.color) };
    }

    // dispatch(line) -> rendered string (peer of repl.evaluate). A bare path
    // with no verb navigates (silent cd); a verb executes against the resolved
    // node and the result is rendered. dispatch never throws at a user —
    // unknown path/verb render as 'failure — ...' (open-q #13).
    function dispatch(line) {
        return dispatchOk(line).text;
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
        var ctxNode = ctx.error ? null : ctx.path[ctx.path.length - 1];
        var verbBefore = !!parseLine(before, root, session.cwd).verb;

        // In slash/absolute token style (`/a/b`) a container child completes
        // with a trailing '/' so Tab keeps drilling into the subtree (shell
        // dir-style) instead of a space that ends path navigation. Only for
        // slash tokens — relative segments are space-separated (`system identity
        // print`), where a '/' wouldn't resolve.
        var slashStyle = token.charAt(0) === '/';
        var raw = [];
        if (ctxNode && !verbBefore) {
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
        setColor: setColor,
        subscribe: subscribe,
        setModalHandler: setModalHandler,
        modalSupported: modalSupported,
        openModal: openModal
    };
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
    var url = 'file://' + __dirname + '/cli-tui.qml';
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
// `set`/`add` (lib/cli-form.qml). One model, projected — no line grammar.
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
    var url = 'file://' + __dirname + '/cli-view.qml';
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
    render: render
};
