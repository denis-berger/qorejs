# Hierarchical CLI framework — RouterOS-style modal command interface

> **Changed since (2026-12-26, review slice 13):** how to use it is in
> `docs/qorejs/15-cli.md` now. Values with blanks go in quotes, words without a meaning are
> errors, `print detail` exists, an index counts only in the last print of the same node, Ctrl-C
> drops the line first. The web projection is `lib/cli-web`. What is said below about these
> points is from before.
>
> **Status: design-complete; explorer + CRUD slices (sequencing steps 1–2) +
> the `js` modal verb (step 4, REPL interop) + **custom verbs** (`cli.verb`) +
> **`export`** (replayable command script) + **`import`** (its mirror — replays an
> exported script via `import file=<path>` / `tree.replay(text)`, closing the
> round-trip) + **SQL backend** (step 3a, `cli.sql`)
> LANDED in `lib/cli.js`.** Tree +
> navigation + path-aware prompt + `print` + Tab/`?` completion + help, plus
> `add`/`set`/`remove`/`find` with selector grammar and schema validation over
> the Array backend, `js` (one-shot + modal JS eval over the global `repl`,
> multi-line via `repl.isComplete`, `.exit` returns), and **custom verbs**
> (`cli.verb(name, run)` on a resource's `spec.verbs` — `run(node, opts,
> session)` returns an envelope or a bare value auto-wrapped as `{ok, text}`;
> `opts.args`/`opts.params` carry the raw + field=value args; surfaced in
> completion/help by kind) are implemented and tested
> (`tests/test-cli.js`, `examples/cli-explorer.js`). `export` emits
> `<path> add field=value ...` lines (containers recurse; schema fields only, no
> backend id; bools round-trip; singletons deferred with step-3). **`cli.sql`**
> (`cli.sql(db, table, {key})`) is the second backend — full CRUD over one
> QSqlDatabase table, same dumb contract as `cli.array` (id = pk value,
> `row.id` decorated; lazy `require('qore:sql')` so the module stays QtCore-pure
> unless a SQL backend is wired); `runVerb` now catches backend throws so a SQL
> error renders as a `failure — ...` envelope (design #13 — dispatch never
> throws). Keys: auto-INTEGER (id = `lastInsertId()`) or natural (`opts.key`
> names a schema column; `add` supplies it, a `set` that changes it re-reads
> under the new key). BOOL fields round-trip: the tree builder calls the
> optional backend hook `bindSchema(schema)`, and `cli.sql` maps SQLite's 0/1
> back to true/false on read (2026-10-04). Covered by `tests/test-cli-sql.js` (`// requires: sql`) +
> `examples/cli-sql.js` (file-backed SQLite, persists across runs). The QObject
> backend (step 3b — `cli.qobject(obj)`, a LIVE view of one QObject) LANDED:
> schema is reflected from the `QMetaObject` via `repl.schemaOf` (a new
> `Repl` Q_INVOKABLE exposing the existing meta-walk), surfaced through a new
> `backend.schema()` seam ("node wins" — declare `schema` to curate a subset);
> singleton nodes gained `set` (no selector — the node is one row) + export
> (emits `<path> set ...`, readOnly fields skipped). print reads live each call,
> set writes through to the real object; add/remove throw → failure envelope.
> v1 limit: Qt enum props read as their int from JS, so enum round-trip by key
> name is not wired (reflection reports the type + values; reads show the int).
> Covered by `tests/test-cli-qobject.js` + `examples/cli-qobject.js`. The
> live-system backend (step 3c — `cli.live(readFn, {schema, key, update})`, a
> view over a function returning fresh OS state each call) LANDED: `list`/`get`
> re-run `readFn` every call (a change underneath shows on the next `print`),
> the opaque `id` is a **natural key** via `opts.key` (interface name/pid/hostname
> — live data has stable names, not generated ids), read-only by default
> (`add`/`remove`/`set` throw; `opts.update` enables `set`). Completes the
> backend quartet (array/sql/qobject/live) and **closes sequencing step 3**.
> Covered by `tests/test-cli-live.js` (synthetic + gated `/proc` smoke) +
> `examples/cli-live.js` (real `/proc/uptime` + `/proc/meminfo`). **Step 5 (TUI
> line host) LANDED** (`lib/cli-tui.qml` + `cli.runTui`, a `Tui.InlineRegion`
> front-end over the CLI core's four-call surface, sibling of `repl-tui.qml`;
> `examples/cli-tui.js` + pty-driven `tests/test-cli-tui.sh`). **Change
> notification LANDED** (`core.subscribe(path, cb)` + a backend's optional
> `onChanged(cb)`): the qobject backend connects each `Q_PROPERTY` NOTIFY signal
> — surfaced as a per-field `notify` name by `Repl::schemaOf` — so a write,
> whether a CLI `set` or a direct JS assignment, fires the subscriber (one
> channel for both in-band and out-of-band); `core.subscribe` multiplexes it to
> every subscriber on a node. array/sql/live backends offer no `onChanged`
> (in-band or pull-only), so `subscribe` there returns a harmless no-op
> unsubscribe. Covered by `tests/test-cli-qobject.js` (subscribe/unsub,
> multi-subscriber fan-out, no-onChanged + unknown-path no-ops). **Step 6
> (schema-driven TUI projection) LANDED** — `lib/cli-view.qml` +
> `cli.runView(core)`: a fullscreen tree+table+form projection over the model
> (no line grammar), live-refreshed via `subscribe`, with a per-cell-styled
> `Tui.Table` (bool cells tinted green/red). See sequencing step 6. The Wui
> projection LANDED too (`CliWeb`, `plans/done/024-cli-wui.md`). Remaining, all
> deferred polish: UI hints, `enable`/`disable`, richer `find` operators,
> REPL-hosts-CLI (front-end swap), `qorejs/cli` install rule, candidate menus +
> history persistence. The doc captures the
> shape and seams so future-us builds in one direction rather than re-deriving
> it.
> (2026-07-16 pass: model/grammar/renderer layer split, structured verb
> results, backend change notification, §Projections — the tree also drives a
> TUI/Wui, not just a line CLI. Same date: open questions **1–7, 9–11, 13
> DECIDED** — see table. **Design-complete**; #8 (line-renderer coloring) now
> DECIDED+LANDED too (2026-07-22, opt-in ANSI via `setColor`). Open only #12
> (UI-hint content), deliberately left for TUI-projection feedback.)

## Context — the paradigm

MikroTik RouterOS (and Cisco IOS / Juniper JUNOS): a **modal, hierarchical
CLI** where the command space is a tree you navigate like a filesystem —

- a **path-aware prompt** that *is* your location: `[admin@MikroTik] /interface wireless>`;
- **navigation** — absolute (`/ip/firewall/filter`), relative (`firewall`), `..`,
  `/`, and absolute paths double as command prefixes from anywhere;
- **context-sensitive help and completion** — `?` lists the submenus + verbs
  available *here*; `verb ?` lists that verb's params; `param=<TAB>` completes
  values;
- a **common verb set** synthesized per level — `print` (table / `detail` /
  `where`), `add`, `remove`, `set`, `enable`/`disable`, `find`, `export`;
- **items** addressed by number, name, list (`0,2,5`), range (`2-5`), or
  `find type=ether`;
- **`set` against a typed property schema** (with validation + completion).

This is *the* admin UX embedded boxes want, and qorejs exists for embedded
sysadmin — so a reusable **framework** for building these is squarely on-mission.

## Core model — a peer to `repl`, not a front-end

The framework is a pure-JS module you `require` (peer to `lib/test.js`, the
existing in-repo JS framework module — no C++/dlopen needed; it composes the
QSql/QObject/syscall bindings that already exist). Internally it is **three
layers** (the split is load-bearing — see §Projections):

1. **Model** — the tree + schemas + backends. Verbs execute here and return
   **structured results** (`{items, schema, ...}`), never formatted text.
   UI-agnostic; a TUI/Wui front-end calls this layer directly.
2. **Grammar** — line parsing: paths, verbs, selectors, `param=value`,
   completion, `?`-help. Turns a line into a model call.
3. **Renderer** — turns a structured result into output. The *line renderer*
   (text tables / detail views) is just the first one.

The grammar+line-renderer surface mirrors the `repl` core 1:1, so the *same*
front-ends drive it:

| `repl` core | `cli` framework |
|---|---|
| `evaluate(src)` | `dispatch(line)` — parse + exec against the current path → output |
| `complete(text, cursor)` | `complete(line, cursor)` — context-sensitive candidates |
| `signature(text, cursor)` | `help(line)` — context help text |
| (implicit `> `) | `prompt()` — the path-aware prompt string |

That parallel is the load-bearing insight: **any front-end that can host the
REPL can host the CLI** by swapping those four calls. The cooked-mode reader,
the Tui line front-end, and (later) a full-screen TUI modal are all
pre-existing hosts — see `done/019-tui-from-repl.md`. But the line grammar is only one
projection of the model — see §Projections.

## The command tree

Three node kinds:

- **Container** — groups children (`/ip` → `address`, `firewall`). Navigation +
  `print`-the-children only.
- **Resource** — a managed set of items with a schema + the synthesized CRUD
  verbs (`/interface`, `/ip firewall filter`). The common case.
- **Singleton** — one object whose properties you `print`/`set`
  (`/system identity`). Maps naturally to a QObject.

Sketch (API illustrative, not final):

```js
const cli = require('qorejs/cli');

const tree = cli.tree({
  interface: cli.resource({
    schema: { name: 'string', type: ['ethernet','wireless'], running: 'bool' },
    backend: liveSystem(listInterfaces),          // see §Backends
    verbs: [cli.verb('monitor', monitorInterface)],
  }),
  ip: {
    firewall: {
      filter: cli.resource({
        schema: { chain: ['input','forward','output'], action: ['accept','drop'], src: 'string' },
        backend: cli.sql(db, 'filter_rules'),     // print → SELECT, add → INSERT
      }),
    },
    address: cli.resource({ schema: { address: 'string', interface: 'string' } }),
  },
  system: {
    info:    cli.singleton({ object: sysInfo }),  // QObject → schema from QMetaObject
    identity: cli.singleton({ schema: { name: 'string' } }),
  },
});

tree.dispatch('/interface print');        // or relative to a cd'd context
tree.complete('interface wi', 11);        // → wireless
tree.help('set');                         // set's params at this level
```

## What the framework synthesizes

From the tree + per-node schema + backend, with zero per-node code:

- **`print`** — table view; `print detail` / `detail-only`; `print where <expr>`
  (filter); all formatted from the schema.
- **`add <params>`** — validate against schema, persist via `backend.add`.
- **`remove <selector>`** — resolve the selector to items, `backend.remove` each.
- **`set <selector> <params>`** — validate, `backend.update`.
- **`enable`/`disable <selector>`**, **`find <expr>`**, **`export`** (emit a
  replayable script).
- **completion** — child submenus + verbs at a container; a verb's param names
  after the verb; param *values* (enum members, sibling-item names via
  `backend.list`, or a custom completer); path prefixes (`/ip/fire<TAB>`).
- **help** — `?` lists submenus + verbs; `verb ?` lists params; `param=?` values.

Nodes opt out / extend: custom verbs, hidden params, read-only schema (drops
`add`/`set`), custom validators/completers.

All synthesized verbs execute at the **model layer** and return structured
results; the line renderer formats them. So a verb written once is reusable
unchanged by the TUI/Wui projections (§Projections) — never format inside a
verb.

## Backends — the pluggable seam (the central design question)

A Resource's items don't live in the framework; a **backend** does:

```js
backend = {
  list(filter?)     → item[]     // print / find / value-completion
  get(id)           → item       // selector resolution
  add(props)        → id         // add
  update(id, patch) →            // set
  remove(id)        →            // remove
  schema()          → [...]      // (or declared on the node)
  onChanged(cb)?    →            // OPTIONAL: items changed out-of-band —
}                                //   live TUI/Wui views subscribe to
                                 //   refresh; the line renderer never does

Contract fine print (decided — see open question #1): validation happens in
the **framework** before `add`/`update` (backends stay dumb); `id` is opaque
and backend-chosen (index / rowid / name — the framework never interprets it);
`filter` is a plain `{field: value}` equality map in v1 (pushdown optional —
`find`/`where` default to a framework-side filter over `list()`); items are
plain JS objects, extra fields tolerated. All sync in v1 (see #2).
```

Built-in backends:

- **Array** — in-memory JS array. Default; for static config + tests.
- **SQL** — wraps a `QSqlDatabase` table (`cli.sql(db, table)`). `/ip/firewall/
  filter print` → `SELECT`; `add` → `INSERT`. The embedded-config-store case.
- **QObject / Singleton** — driven by the `QMetaObject` (read-only props ⇒ no
  `set`/`add`). Schema, `print`, value-completion all derived from reflection.
- **Live-system provider** — a small user object over `/sys`, network
  interfaces, processes, etc. — read/write real state.

This seam is what makes it a *framework* useful for real admin, not a toy: the
tree/schema/verbs are generic; the data shape is pluggable.

## Two synergies that make it qorejs-native

1. **QObject-backed nodes get the schema for free.** The REPL already recovers
   a wrapped class's `QMetaObject` to drive `complete`/`signature` (the
   meta-object walk in `Repl::complete`/`signature`). A CLI node wrapping a
   QObject reuses *that same walk* to derive its property schema — so
   `print`/`set`/value-completion come for free. `/system info print` against a
   `QSysInfo`-like object is nearly automatic.
2. **The scripting language is already qorejs.** RouterOS bolted on its own
   `:put`/`:for`/`:if` DSL because it had no host language. qorejs needs none: a
   `/js` context (or verb) hands a line to `repl.evaluate`; conversely a script
   `require`s the framework, builds a tree, drives it programmatically, and
   asserts on `dispatch()` output — so **the whole CLI is unit-testable in
   `lib/test.js`**. `export` and the programmatic API are the same tree, so
   config-as-script and config-as-code are one object.

## Projections — one model, CLI/TUI/Wui front-end families

RouterOS again shows the shape: **WinBox** (its GUI) is generated from the
same command tree + schema as the CLI. The tree/schema/backend model is
UI-agnostic; the line grammar is only one projection of it. qorejs has three
natural projection targets, and the widgets for the second already exist:

| Model concept | Line CLI | TUI (`import Tui`) | Wui (`plans/020-wui.md`) |
|---|---|---|---|
| Container | path navigation / `cd` | `Tree` / `List` menu | nav sidebar / `Router` |
| Resource + `print` | text table | `Table` (rows = `list()`) | `<table>` |
| `add`/`set` + schema | `param=value` line | form — widget per field type | HTML form |
| Singleton | `print` / `set` | property form | property form |
| Selector | `0,2,5` / `find ...` | `Table` row selection | row selection |
| `?` help | help text | status bar / help pane | tooltips |

The TUI projection is a QML document that *walks the tree*: containers become
menus, a Resource's `schema()` decides each field's widget (enum →
`RadioSet`/`SelectionList`, bool → `Checkbox`, string → `Input`), `print`
results fill a `Table`. Hostable standalone (a `Screen`) or as the
`tui-from-repl` modal. The Wui projection is the same walk with the Wui
vocabulary — an embedded box declares its tree **once** and gets CLI + TUI +
web admin.

What the projections demand of the core — the reason for the layer split:

- **Structured results.** A TUI can't parse a formatted table. Model verbs
  return data; renderers format it. Sketch:

  ```js
  node.exec('print', { where: ... })    // → { items: [...], schema: [...] }
  node.exec('set', { selector, patch }) // → { ok, errors: [{field, msg}]? }
  ```

  The line renderer turns `{items, schema}` into a text table; `Table` binds
  it directly. Retrofitting this under a string-returning `dispatch` is the
  expensive path — decide the envelope before code (open question #11).
- **Change notification.** The line CLI is request/response; a live TUI table
  wants "items changed → refresh". Hence the optional `onChanged` in the
  backend seam. Views subscribe; `dispatch` never does.
- **Non-blocking.** A TUI shares the event loop, so a slow backend must not
  block. Raises the stakes on open question #2 (sync vs promise results) —
  and V4 has no `async`/`await` (quirk #2), so any async contract is `.then`
  chains end-to-end.
- **UI hints** (labels, column order/width, grouping) — deferred. Keep schema
  v1 minimal but make each field an extensible bag (`{ type, ... }`) so hints
  attach later without reshaping (open question #12).

Explicit v1 scope: the framework ships the **model contract** the projections
consume, plus the grammar + line renderer. The TUI and Wui documents came as
follow-ups (sequencing steps 6 and 7), and neither needed the contract
reshaped — only additions (`subscribe`, `ids`, typed verb params, `caps`).

## Sequencing — explorer first

1. **Explorer** *(LANDED in `lib/cli.js`)* — tree, navigation, path-aware
   prompt, `print` (table), context `?`/Tab completion, Array backend. A usable
   config browser, and it de-risked the tree + completion engine before any
   mutation. The model/grammar/renderer split is laid here from day one —
   `print` returns `{items, schema}`, the line renderer formats.
2. **CRUD** *(LANDED — `add`/`set`/`remove`/`find` + selector grammar + schema
   validation)* — `enable`/`disable` deferred pending an enabled-field
   convention. **Custom verbs** (`cli.verb`, §Nodes opt out / extend) also
   LANDED: `execVerb` routes a resource's `spec.verbs` by name before the
   builtin verbs, returning the handler's envelope (bare value auto-wrapped);
   already surfaced in completion/help.
3. **Backends** — SQL *(LANDED — `cli.sql(db, table, {key})`, step 3a; the
   Array contract over one QSqlDatabase table, lazy `require('qore:sql')`;
   `tests/test-cli-sql.js` + `examples/cli-sql.js`)*, then QObject
   *(LANDED — `cli.qobject(obj)`, step 3b; a live one-row view of a QObject,
   schema reflected via `repl.schemaOf` + a `backend.schema()` seam; singleton
   `set` (no selector) + export; `tests/test-cli-qobject.js` +
   `examples/cli-qobject.js`)*, then live-system
   *(LANDED — `cli.live(readFn, {schema, key, update})`, step 3c; re-runs
   `readFn` every read (live), natural-key `id` via `opts.key`, read-only by
   default (`opts.update` enables `set`); `tests/test-cli-live.js` +
   `examples/cli-live.js`)*. **Step 3 complete** — the backend quartet
   (array/sql/qobject/live) is in. `runVerb` catches backend throws (backend
   errors → `failure` envelope), so every backend gets the design-#13 "dispatch
   never throws" contract for free.
4. **`export`/`import`** round-trip + `/js` interop with `repl.evaluate` —
   the `js` verb (one-shot + modal, design #6) LANDED in `lib/cli.js`;
   `export` LANDED, and **`import` LANDED** (the mirror: `import file=<path>`
   reads a script, replays each non-blank/`#` line through `dispatch`; the core
   `tree.replay(text)` does the same from JS, closing the round-trip). Failures
   accumulate + keep going (design #13). `tests/test-cli-import.js`.
5. **TUI line host** *(LANDED — `lib/cli-tui.qml` + `cli.runTui(core)`)* — the
   *line* CLI hosted full-terminal in a `Tui.InlineRegion` (scrollback transcript
   above a bottom prompt), the direct sibling of `app/qorejs/repl-tui.qml`:
   same InlineRegion + `Input` machinery, but driving a CLI **core** through its
   four-call surface (`prompt`/`dispatch`/`complete`) instead of the `repl`
   global — proving "any front-end that hosts the REPL hosts the CLI." `cli.runTui`
   does the `Qt.createComponent`/`createObject` wiring (a required module's
   `__dirname` resolves `cli-tui.qml` beside `cli.js`) and pins the event loop
   open with a never-firing `setInterval` (the JS equivalent of the C++ host's
   `tracker.disableAutoQuit()` — without it the idle auto-quit, quirk #5, tears
   the loop down ~5 ms after the launching script's top level finishes, before a
   single keystroke). Navigation refreshes the prompt, `print`/`add`/`?` render
   to the transcript, Tab drives `core.complete` (inline common-prefix extension +
   `ls`-column candidate listing lifted from repl-tui), Up/Down = in-memory
   history, Ctrl-D/Ctrl-C quit. `examples/cli-tui.js` +
   `tests/test-cli-tui.sh` (pty-driven, sibling of `test-repl-tui.sh`).
   **Colored output LANDED** (open-q #8): `core.setColor(true)` (auto-enabled by
   `runTui`) emits ANSI — bold header, green/red bools, red failures — through
   `InlineRegion.log()` verbatim; cooked-mode/pipes stay plain.
   *Deferred:* candidate menus / detail panes, history persistence — polish over
   the working line-in-TUI core.
6. **Schema-driven TUI projection** *(LANDED — `lib/cli-view.qml` +
   `cli.runView(core, path?, {pollMs?})`)* — the second front-end over the
   model, no line grammar. A fullscreen `Tui.Screen` walks the whole command
   tree: a left `Tui.Tree` of containers (deep-links to `path` on launch via a
   flat-index scan of the nav model, since `Tui.Tree.visibleRows()` strips
   `data`), a right `Tui.Table` for the selected resource/singleton (rows =
   `exec('print')`, columns from `node.schema`; a singleton is just a 1-row
   resource here — `exec('set',{params})` routes to `execSetSingleton` by kind),
   and a modal `Popup` form for `set`/`add` with one widget per schema field
   type (string/int/float→`Input`, bool→`Checkbox`, enum→`List`, readOnly→shown
   dim + filtered from the submit). The form reads the RAW item via
   `exec('print')`, not `tbl.currentItem` — the table holds styled rows. Live
   refresh via `core.subscribe(path, refresh)` (the just-landed push channel; a
   qobject NOTIFY fires for any write), plus manual `r`, plus opt-in `pollMs`
   for pull-only backends (array/sql/live). Single-letter verbs `e` (set) / `a`
   (add) / `r` / `?` work regardless of pane focus; Tab toggles tree↔table.
   Closes the `onChanged` loop end-to-end. **Prereq C++ tweak:** `Tui.Table`
   gained per-cell styling — a cell value may be `{text, fg?, bg?, attrs?}`
   (per-cell fg/bg win over base+selection; attrs compose) — so the projection
   tints bool cells green/red to match the line renderer's open-q #8 coloring
   (`lib/tui/widgets/table.cpp` `styledCell()`, both paint paths). Covered by
   `examples/cli-view.js` + pty-driven `tests/test-cli-view.sh`, and
   `tests/tui/test-tui-table-styled.sh` for the per-cell colors.
7. **Wui projection** *(LANDED 2026-10-03 — `plans/done/024-cli-wui.md`)* — the
   third front-end: a pure-QML `CliWeb` module (`lib/cli-web/CliView.qml`,
   `import CliWeb`) served by `qorejs --serve-web`. The served DOCUMENT builds
   the core (a `QJSValue` never crosses session engines) and binds `CliView`'s
   `path` to its `Router`, so the cli path IS the URL. Nav links, a keyed-
   Repeater table per resource/singleton, a schema-driven form for add/set and
   typed verbs (only dirty fields on set), inline remove confirm, a button per
   custom verb, export. Security: the view calls `core.exec` only — `js` and
   `import` are unreachable from a browser — and `readOnly` (from
   `Page.principal`) means the write controls are never created. Core
   additions on the way: the `ids` selector (a row named by the id the view
   rendered, never an index — fixed the same latent race in `cli-view.qml`),
   **typed custom-verb params** (a schema-shaped `params` is validated +
   coerced + defaulted before `run()` on every front-end), and a backend
   **`caps`** hint (`cli.live` declares add/remove off). Example: one tree
   (`examples/wui/admin-tree.js` — live `/proc`, SQLite, a QObject singleton)
   behind `examples/wui/cli-admin.qml` (web) and `examples/cli-admin.js`
   (line / `--view` / one-shot). Docs: `docs/wui/cli-web.md`. Tests:
   `tests/tui/test-wui-cliweb.sh`.

## Open questions

| # | Question | Notes |
|---|----------|-------|
| 1 | Backend seam shape | **DECIDED (2026-07-16):** the `list/get/add/update/remove/schema` interface + optional `onChanged` (§Projections), sync v1 per #2. Validation lives in the *framework* (schema-checked before `add`/`update`), so backends stay dumb; `find`/`where` = framework-side filter over `list()`, backend `filter` pushdown optional. `schema()` may come from the backend (QObject reflection) or the node declaration — node wins. Sub-decisions: **id is opaque** (backend-chosen — index/rowid/name; framework never interprets, selectors resolve via `list()`+match); **`filter` v1 is a plain `{field: value}` equality map** (expression pushdown later); **items are plain JS objects** — extra fields tolerated, renderers show schema'd ones. Rejected: per-verb backend methods (leaks verb semantics, kills synthesis) and a mandatory query-language contract. |
| 2 | Async completion / dispatch | **DECIDED (2026-07-16): sync v1, thenable-ready contract.** Everything implemented sync (Array/SQL/QObject backends all are), but the front-end contract is documented as "`dispatch` returns display value **or thenable**" — hosts check `typeof result.then === 'function'` and await if so (~5 lines each), so a future remote/async backend returns Promises without breaking hosts. `complete` stays sync-only: an async backend simply offers no item-name value completion (graceful degrade; the Tui `complete` contract is sync). Rationale: all-async would tax every renderer/test with `.then` chains (no `async`/`await` — quirk #2; swallowed throws — quirk #17) for zero v1 backend needing it; all-sync would lock out remote backends without a breaking change. |
| 3 | Schema declaration DSL | **DECIDED (2026-07-16): terse-with-normalization.** Author writes either form per field — `'string'` / `['2g','5g']` (array = enum shorthand, kept) or a canonical bag — and the framework normalizes at tree-build time (`'string'` → `{type:'string'}`, `['2g','5g']` → `{type:'enum', values:[...]}`). Everything downstream (validation, completion, renderers, TUI form generation) sees only canonical bags — one code path. Bag is extensible (unknown keys tolerated — the #12 UI-hint seam). v1 bag fields: `type` (`string\|int\|float\|bool\|enum`), `values`, `required`, `default`, `min`/`max`, `readOnly` (printed, rejected by `set` — maps QObject read-only props), `validate?` (returns `true` or error string, feeds #13's `{field, msg}`), `complete?` (returns candidate strings, sync per #2). Rejected: terse-only (no extras seam), string mini-language, builder classes. |
| 4 | Module home | **DECIDED (2026-07-16):** (a) start as single-file `lib/cli.js` beside `lib/test.js` (no examples/-then-promote detour); split into `lib/cli/*.js` behind a hand-written `lib/cli.js` facade when it hurts — the loader has no `index.js`/package resolution (checked `require.cpp`: request verbatim + `.js`/`.json` per dir), but explicit subpaths work. (b) Deployed require string is **namespaced `require('qorejs/cli')`** (install as `<searchpath>/qorejs/cli.js`) — bare `require('cli')` would squat a generic name in the shared path. In-repo tests/examples use relative `require('../lib/cli')` like `test.js`. (c) Install wiring — **LANDED (2026-10-19)**: root `CMakeLists.txt` installs `lib/{test,cli}.js` to `<prefix>/lib/qorejs/js/qorejs/` (Buildroot's stock cmake install carries it; no `qorejs.mk` change), and the loader searches `<exe-dir>/../lib/qorejs/js` before `/usr/lib/qorejs/js`, so any prefix is self-contained (`tests/test-install-js.sh`). Adjacent, out of scope: installing `test.js` as `qorejs/test` the same way. |
| 5 | Selector grammar | **DECIDED (2026-07-16): v1 =** index + comma list + range (`3` / `0,2,5` / `2-5`) + bare name. Index refers to **last-`print` order** (RouterOS semantics — grammar layer holds per-session print order; numbers valid only after a `print`). Digits-only token = index, else name; "the name" = the schema field named `name` (node may override via `nameField`; no name field = index-only). `find` v1 is **equality conjunctions only** (`find type=ether running=yes`), mapping straight onto #1's `{field: value}` filter — no expression parser. Zero-item resolution = `{ok:false, errors:[{msg}]}` per #13; multi-item verbs return affected items in `items`. Deferred: comparison/regex/boolean operators, and `[find ...]` nested in selector position (v1 workaround: run `find`, then `set 0,1,2` on its printed indices). |
| 6 | REPL interop shape | **DECIDED (2026-07-16): v1 = CLI-hosts-REPL only.** A `js` **verb available at every level** (not a `/js` tree node — not navigable state), two sub-forms: one-shot (`js db.close()` — calls the global `repl.evaluate`, wraps the display string in `{ok:true, text}`) and modal (bare `js` enters JS mode — grammar layer holds a mode flag, `prompt()` reflects it, lines go to `repl.evaluate` until `.exit`, multi-line via `repl.isComplete`). Nearly free: same engine, so CLI-built objects are visible from JS and back — the RouterOS-DSL replacement. **Clarified (2026-07-22): `js` is a GLOBAL first-token-only command, not a path-prefixed verb.** It runs in the one shared engine, unscoped to any CLI path, so a path prefix would be semantically inert — `interface js code` is deliberately rejected (`unknown verb 'js'`); "available at every level" means reachable from any cwd as the first token (cd there, then `js`). Completion mirrors this (js offered only at first-token position, never after a path prefix), unlike the genuinely path-scoped `export`/`import` (which act on the prefixed node's subtree). **JS-payload completion works both ways:** modal js mode delegates Tab to `repl.complete`, and a one-shot `js <expr>` does too — everything past the `js ` token is completed by the REPL's meta-object walk (`js Sys.<TAB>` → Sys's members) with offsets shifted past the prefix. **Container completion is dir-style:** in slash/absolute token mode (`/a/b`) a container child completes with a trailing `/` so Tab keeps drilling (`/sys<TAB>` → `/system/` → `id<TAB>` → `/system/identity `); leaf nodes (resource/singleton) and verbs complete with a space. Relative (space-separated) segments never get a slash — `system identity print`, where `/` wouldn't resolve. **REPL-hosts-CLI deferred**: works programmatically today (`t.dispatch(...)` from `-i`), but proper hosting needs the front-end swap — front-ends driving an abstract `{prompt, dispatch, complete, help, isComplete}` core pointer instead of the hard-wired `repl` global. That lands with `tui-from-repl`'s dot-command registry (approach #2) — decide it there, once, for both. The framework's 4-call surface is already shaped for that swap. |
| 7 | `export` format | **DECIDED (2026-07-16):** emit **CLI command syntax** (`add name=eth0 ...` lines, replayable through `dispatch`) — readable by the admin audience, round-trips through the grammar already built. A JS emitter can come later (the model is `require`-able anyway). |
| 8 | Coloring / formatting | **DECIDED + LANDED (2026-07-22): opt-in ANSI in the line renderer.** `render(env, color)` emits raw ANSI SGR when the flag is set — header **bold**, bool `true` green / `false` red, failure lines red — padding by PLAIN value length so zero-width escapes don't skew columns. Off by default so cooked-mode/pipes/tests stay plain; the core exposes `setColor(bool)` and `cli.runTui` turns it on (Tui output always lands on a TTY, and `InlineRegion.log()` passes ANSI through verbatim — BBCode markup would NOT, since log() doesn't route through a markup-aware Label). Kept minimal/tasteful; richer per-field styling (dim readOnly, enum tints) attaches later via the schema bag (#12). |
| 9 | Referential integrity | **DECIDED (2026-07-16): v1 punts** — no cross-node validation. A `ref` field type (validating against another node's `list()`) is reserved in the schema bag for later; it needs the value-completion machinery anyway, natural follow-on. |
| 10 | Permissions / levels | **DECIDED (2026-07-16): out of scope v1.** Seam reserved: optional per-node/per-verb `guard(ctx)` callback in the tree declaration — one key, zero v1 implementation, unused by v1 front-ends. |
| 11 | Structured result envelope | **DECIDED (2026-07-16): one uniform envelope for every verb** — `{ok, items?, schema?, errors?, text?}`. `ok` always present; `items`+`schema` for data verbs; `errors: [{field?, msg}]` on failure; `text` the escape hatch for prose-output custom verbs. Renderers are generic over it (line → table/print, TUI → `Table`/field-highlight) and never know which verb ran; per-verb shapes rejected (would push verb knowledge into every renderer). |
| 12 | Schema UI hints | Per-field extensible bag reserved (`{ type, ... }`); what (if anything) ships in v1 — labels? column order? Who consumes: line renderer widths vs TUI form layout. |
| 13 | Error/output contract | **DECIDED (2026-07-16): two error classes, two mechanisms.** (1) **User errors → envelope, never throw**: validation failures, empty selector resolution, unknown path/verb/param (grammar errors too — `dispatch` never throws at a user), backend refusals — all return `{ok:false, errors:[{field?, msg}]}`. `field` present when attributable to one param (TUI form highlights it; line renderer prints `failure: <field> — <msg>`); errors **accumulate** (validate all fields before returning — one round-trip fixes a whole bad `add`). On the thenable path (#2), failure = *resolved* envelope with `ok:false`, NOT a rejected promise (rejection reserved for transport/bug-level failure; also quirk #17 — V4 swallows throws in `.then`). (2) **Programmer errors → throw at tree-build time**: malformed schema, backend missing a contract method — bugs in the embedding script, fail fast before any prompt; never throw from `dispatch` at runtime. Later, not v1: `hint` key ("did you mean") in the extensible error bag; script-mode exit codes stay the caller's job (framework never touches process exit). |

## Key insights

1. **It's a peer to `repl`, not a front-end.** Same four entry points
   (`dispatch`/`complete`/`help`/`prompt`); hostable by every front-end the REPL
   is. Building a CLI ≠ building a UI.
2. **Schema-driven synthesis is what makes it a framework.** Declare tree +
   schema + backend; `print`/`add`/`set`/`remove`/completion/help fall out.
   Per-node code is the exception, not the rule.
3. **Backends are the pluggable seam.** Array/SQL/QObject/live-system — that
   pluggability is what makes it useful for real embedded admin vs a toy.
4. **QObject-backed nodes reuse the meta-object walk** already built for
   `repl.complete`/`signature` — schema, print, and value-completion for free.
5. **The scripting language is qorejs itself.** No `:put`/`:for` DSL; `/js` ↔
   `repl.evaluate`, and the tree is `require`-able and unit-testable.
6. **Explorer-first de-risks.** Tree + navigation + `print` + completion before
   CRUD; the hard part (the context engine) lands before mutation semantics.
7. **Composes with `tui-from-repl`.** Hosted as dot-commands (approach #2) or a
   modal TUI (approach #3); the framework is agnostic to which.
8. **The tree is a UI-agnostic model; front-ends are projections.** Line CLI,
   schema-driven TUI menus/forms/tables, Wui admin pages — one declaration,
   three surfaces (RouterOS CLI ↔ WinBox precedent). This forces the
   model/grammar/renderer split and structured verb results — cheap to decide
   now, expensive to retrofit under a string-returning `dispatch`.

## Related

- **`done/019-tui-from-repl.md`** — this is the concrete "custom command interface" that
  doc gestures at. Its approaches #2 (`.foo` dot-commands) and #3 (modal TUI)
  are two *hosting strategies* for an instance of this framework; the framework
  itself is front-end-agnostic. Family diagram lives there.
- **`done/005-interactive-hosting.md`** — the CLI is another front-end-agnostic command
  core over the runtime, a sibling to `repl`. The CLI↔REPL interop (`/js` ↔
  `repl.evaluate`) is the "command prompt that launches a JS REPL" (reverse
  pattern) meeting the forward pattern in one process.
- **The `repl` core** (`lib/qore-runtime/repl.*`) — the API this framework
  mirrors and (via `/js`) delegates into; its meta-object walk is the basis for
  QObject-backed nodes.
- **`020-wui.md`** — the third projection target (§Projections): the same tree
  walk with the Wui vocabulary yields a web admin page. Designed, not
  implemented; the CLI framework only needs its model contract to be
  projection-ready, not Wui itself.
- **The `Tui` widget set** — `Tree`/`List`/`Table`/`Input`/`Checkbox`/
  `RadioSet`/`SelectionList` already cover the TUI projection's widget needs;
  no new widgets required for a first schema-driven TUI.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **Hierarchical CLI framework** — `plans/018-hierarchical-cli.md`: a RouterOS-style
  modal command interface (navigate the command tree like a filesystem; context
  `?`/Tab; a synthesized `print`/`add`/`set`/`remove` verb set; pluggable
  array/SQL/QObject/live backends; `cli.verb` works on resource AND singleton
  nodes) as a pure-JS module (`lib/cli.js`) — a
  front-end-agnostic peer to the `repl` core, hostable by the same line/TUI
  front-ends. Largely LANDED: tree + CRUD verbs + selector grammar, the four
  backends, `js` REPL interop, `export`/`import` round-trip, the Tui line host
  (`cli.runTui` + opt-in ANSI coloring), change notification
  (`core.subscribe` + backend `onChanged`; the qobject backend wires `Q_PROPERTY`
  NOTIFY signals surfaced by `Repl::schemaOf`), and the schema-driven TUI
  projection (`cli.runView` / `lib/cli-view.qml`: fullscreen tree + table + form
  over the model, live-refreshed via `subscribe`; ships with per-cell-styled
  `Tui.Table` — a cell may be `{text, fg?, bg?, attrs?}`), and the **modal seam**
  (`core.openModal`/`setModalHandler` + the `lib/cli-tui.qml` handler): a verb
  can hand the front-end a fullscreen document over the CLI's own prompt, the
  `plans/done/019-tui-from-repl.md` contract (`signal done(var result)`, one close funnel,
  never `Qt.quit()`) with no C++ — see the RTT entry for the first user.
  **Wui projection LANDED (2026-10-03, `plans/done/024-cli-wui.md`)** — the third
  front-end: the pure-QML **`CliWeb`** module (`lib/cli-web/CliView.qml`,
  `import CliWeb`, zero C++ — the LogView packaging) over `qorejs --serve-web`.
  The served DOCUMENT builds the core by `require` (a `QJSValue` never crosses
  session engines) and binds `CliView { core; path: router.path }` — the cli
  path IS the URL (plain `<a href="#/net/...">`, deep links/back work). Nav,
  keyed-Repeater tables (`exec('print')`, bool cells `on`/`off` classes), a
  schema-driven `Form` for add/set/typed verbs (dirty-only set, field errors
  under the field), inline remove confirm on the keyed delegate, a button per
  custom verb (+ an args line for free-form ones), export; live via
  `subscribe` push + opt-in `pollMs` (an unchanged re-read costs ZERO frames —
  keyed identity + the sync core's value dedup). Two security rules: the view
  calls `core.exec` only, never `dispatch`, so `js`/`import` are unreachable
  from a browser; and `readOnly` (from `Page.principal`) means the write
  controls are never CREATED — every write subtree sits behind a count-model
  `Repeater`, since a hidden control is clickable by a hostile client and an
  absent one is not. Core additions it forced: **`opts.ids`** on set/remove (a
  row named by the id the view rendered — exact `String(id)` match, a missing
  id fails the call; fixed the same index race in `cli-view.qml`), **typed
  custom-verb params** (a schema-shaped `params` object is validated + coerced
  + defaulted before `run()` on every front-end; an array stays free-form),
  and a backend **`caps`** hint (`cli.live` declares add/remove off; the view
  omits those controls — a hint, the throws stay the enforcement). One WUI
  patcher defect fell out: an event flushed only ITS OWN node's pending
  write-backs, so a Save button clicked within the debounce window after
  typing in another field beat the typed value — `lib/web/wui.js` now
  `_flushAll()`s before every event and hook emit (020-wui.md §9.16). Under
  `--broadcast` navigation is shared (one click moves every viewer) — a shared
  screen, not independent admins. Example: ONE tree,
  `examples/wui/admin-tree.js` (live `/proc`, a SQLite file, a qobject
  singleton over `examples/wui/AdminDevice.qml`), behind
  `examples/wui/cli-admin.qml` AND `examples/cli-admin.js`
  (line shell / `--view` / one-shot). **The module brings its own CSS**
  (`lib/cli-web/web/cli.css`, scoped under `.cliweb`, themed by `--cliweb-*`)
  through the general mechanism below. Docs: `docs/wui/cli-web.md`. Tests:
  `tests/tui/test-wui-cliweb.sh` (`wui-dom-check.js` modes `cli`,
  `cli-write`, `cli-hostile`, `cli-admin`). Gaps recorded in 020-wui.md
  §9.14–9.18 (module-provided assets, dialog, default-valued `Option`,
  per-viewer state under broadcast).
