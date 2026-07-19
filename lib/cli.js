// lib/cli.js — hierarchical CLI framework (RouterOS-style modal command tree)
//
// A pure-JS peer to lib/test.js: a UI-agnostic model of a command tree that a
// line CLI, a schema-driven TUI, and (later) a Wui admin page all project from
// one declaration. See plans/hierarchical-cli.md (design-complete).
//
// Three layers (the split is load-bearing for the projections — §Core model):
//   1. Model   — tree + schemas + backends; verbs return a structured envelope,
//                never formatted text. Reached via tree.exec(path, verb, opts).
//   2. Grammar — line parsing (paths, verbs, selectors, param=value), completion,
//                ?-help. Turns a line into a model call. (dispatch/complete/help)
//   3. Renderer— turns an envelope into output (text table / detail / errors).
//
// Status: EXPLORER slice (sequencing step 1) — tree, navigation, print, table
// renderer, completion, help over the Array backend. CRUD (add/set/remove/find/
// export), the `js` modal verb, SQL/QObject/live-system backends, onChanged, and
// the TUI/Wui projections are later steps. The seams here are shaped so they
// slot in without reshaping the model/grammar/renderer boundary.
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
        out.push(field);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Backend layer (open-q #1: dumb CRUD; explorer needs list() only)
// ---------------------------------------------------------------------------

// In-memory array backend. `get`/`add`/`update`/`remove`/`onChanged` are
// reserved for CRUD (step 2); the explorer only lists. `list()` returns a fresh
// copy each call so callers may mutate freely. Filters are applied framework-
// side (design #1: where/find = filter over list()), so list() takes no filter.
function arrayBackend(items) {
    var data = (items && items.length !== undefined) ? items.slice() : [];
    return {
        list: function () { return data.slice(); }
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
function verb(name, run, params) {
    return { __cli: 'verb', name: name, run: run, params: params || [] };
}

function buildNode(name, def, parent) {
    var node = { kind: null, name: name, parent: parent, verbs: [], nameField: 'name' };

    if (def !== null && typeof def === 'object' && def.__cli === 'resource') {
        node.kind = 'resource';
        node.schema = normalizeSchema(def.spec.schema);
        node.backend = def.spec.backend || arrayBackend([]);
        node.nameField = def.spec.nameField || 'name';
        if (def.spec.verbs) node.customVerbs = def.spec.verbs.slice();
    } else if (def !== null && typeof def === 'object' && def.__cli === 'singleton') {
        // Singleton explorer stub: a one-row resource over an empty item. The
        // real QObject-backed singleton (step 3) lands behind the same execVerb
        // seam — one node-kind code path for now.
        node.kind = 'singleton';
        node.schema = normalizeSchema(def.spec.schema);
        node.backend = arrayBackend([{}]);
        node.nameField = def.spec.nameField || 'name';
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

function execVerb(node, verbName, opts) {
    opts = opts || {};
    if (!node) return errEnvelope(null, 'no such node');
    if (node.kind === 'container') {
        if (verbName === 'print') return execPrintContainer(node, opts);
        return errEnvelope(null, "unknown verb '" + verbName + "'");
    }
    if (node.kind === 'resource' || node.kind === 'singleton') {
        if (verbName === 'print') return execPrint(node, opts);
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

function execPrint(node, opts) {
    var items = node.backend.list();
    if (opts.where) {
        var filtered = [];
        for (var i = 0; i < items.length; i++) {
            if (matchWhere(items[i], opts.where)) filtered.push(items[i]);
        }
        items = filtered;
    }
    return { ok: true, items: items, schema: node.schema };
}

function execPrintContainer(node /*, opts */) {
    var items = [];
    var keys = Object.keys(node.children || {});
    for (var i = 0; i < keys.length; i++) items.push({ name: keys[i] });
    return { ok: true, items: items, schema: [{ name: 'name', type: 'string' }] };
}

// ---------------------------------------------------------------------------
// Renderer — generic over the envelope; never knows which verb ran (#8)
// ---------------------------------------------------------------------------

function renderValue(v) {
    if (v === undefined || v === null) return '';
    if (typeof v === 'boolean') return v ? 'true' : 'false';
    return String(v);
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

function renderTable(env) {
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
    lines.push(header);
    for (var i = 0; i < items.length; i++) {
        var row = '';
        for (var c2 = 0; c2 < schema.length; c2++) {
            if (c2) row += '  ';
            row += padRight(renderValue(items[i][schema[c2].name]), widths[c2]);
        }
        lines.push(row);
    }
    return lines.join('\n');
}

function renderErrors(env) {
    if (!env || !env.errors || !env.errors.length) return '(no output)';
    var lines = [];
    for (var i = 0; i < env.errors.length; i++) {
        var e = env.errors[i];
        var line = 'failure';
        if (e.field) line += ': ' + e.field;
        line += ' — ' + e.msg;
        lines.push(line);
    }
    return lines.join('\n');
}

// Render any envelope (table for data verbs, text for prose, errors on failure).
function render(env) {
    if (!env) return '';
    if (env.ok) {
        if (env.text !== undefined) return env.text;
        return renderTable(env);
    }
    return renderErrors(env);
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

// Resolve against root + cwd (cwd = node-path array, cwd[0]===root). Returns the
// full node-path array, or null if a segment is missing. '.', '..', and absolute
// vs relative are all handled here so dispatch reuses it verbatim.
function resolvePath(root, cwd, parsed) {
    var base = parsed.absolute ? [root] : cwd.slice();
    for (var i = 0; i < parsed.segs.length; i++) {
        var seg = parsed.segs[i];
        if (seg === '.') continue;
        if (seg === '..') { if (base.length > 1) base.pop(); continue; }
        var cur = base[base.length - 1];
        if (!cur || !cur.children || !cur.children[seg]) return null;
        base.push(cur.children[seg]);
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
        var cur = work[work.length - 1];
        if (cur && cur.children && cur.children[tok]) {
            work.push(cur.children[tok]);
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

// Parse verb args into model opts. Explorer supports:
//   where <field>=<v> [<field>=<v> ...]   -> { where: { field: v, ... } }
//   detail | detail-only                  -> { detail: true } (flag; v1 renderer ignores)
// Values split on the FIRST '=' (so 'a=b=c' -> key 'a', value 'b=c'). Unknown
// args are tolerated in v1.
function parseArgs(args) {
    var opts = {};
    var i = 0;
    while (i < args.length) {
        var a = args[i];
        if (a === 'where') {
            var where = {};
            i++;
            while (i < args.length && args[i].indexOf('=') !== -1) {
                var eq = args[i].indexOf('=');
                where[args[i].slice(0, eq)] = args[i].slice(eq + 1);
                i++;
            }
            opts.where = where;
        } else if (a === 'detail' || a === 'detail-only') {
            opts.detail = true;
            i++;
        } else {
            i++;
        }
    }
    return opts;
}

// ---------------------------------------------------------------------------
// Completion helpers — verbsFor / commonPrefix / uniqSorted
// ---------------------------------------------------------------------------

// Synthesized verbs available at a node. Explorer: 'print' everywhere; CRUD
// verbs (add/set/remove/find/enable/disable/export) slot in here later, and any
// custom verbs declared on the node.
function verbsFor(node) {
    var v = ['print'];
    if (node && node.customVerbs) {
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
    var session = { cwd: [root], lastPrintOrder: [] };

    function node(pathStr) {
        var p = resolvePath(root, [root], splitPath(pathStr));
        return p ? p[p.length - 1] : null;
    }

    function exec(pathStr, verbName, opts) {
        var n = node(pathStr);
        if (!n) return errEnvelope(null, 'no such path: ' + pathStr);
        return execVerb(n, verbName, opts);
    }

    function prompt() {
        return '[cli] ' + pathToString(session.cwd) + '> ';
    }

    // dispatch(line) -> rendered string (peer of repl.evaluate). A bare path
    // with no verb navigates (silent cd); a verb executes against the resolved
    // node and the result is rendered. dispatch never throws at a user —
    // unknown path/verb render as 'failure — ...' (open-q #13).
    function dispatch(line) {
        var p = parseLine(line, root, session.cwd);
        if (p.error) return 'failure — ' + p.error;
        // A trailing '?' token requests help: a bare '?' explains the current
        // node; 'verb ?' explains that verb. Help never changes cwd.
        var wantsHelp = false;
        if (p.verb === '?') { wantsHelp = true; p.verb = null; }
        else if (p.args.length && p.args[p.args.length - 1] === '?') {
            wantsHelp = true;
            p.args = p.args.slice(0, p.args.length - 1);
        }
        if (wantsHelp) {
            return helpText(p.path[p.path.length - 1], p.verb);
        }
        if (!p.verb) {
            session.cwd = p.path;   // navigation: cd, no output
            return '';
        }
        var n = p.path[p.path.length - 1];
        var env = execVerb(n, p.verb, parseArgs(p.args));
        return render(env);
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
        if (cursor < 0) cursor = 0;
        if (cursor > line.length) cursor = line.length;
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

        var raw = [];
        if (ctxNode && !verbBefore) {
            if (ctxNode.children) {
                var ck = Object.keys(ctxNode.children);
                for (var i = 0; i < ck.length; i++) raw.push(ck[i]);
            }
            var vs = verbsFor(ctxNode);
            for (var j = 0; j < vs.length; j++) raw.push(vs[j]);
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

    return {
        root: root,
        node: node,
        exec: exec,
        dispatch: dispatch,
        prompt: prompt,
        complete: complete,
        help: help
    };
}

module.exports = {
    tree: createCli,
    resource: resource,
    singleton: singleton,
    array: arrayBackend,
    verb: verb,
    render: render
};
