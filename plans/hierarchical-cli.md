# Hierarchical CLI framework — RouterOS-style modal command interface

> **Status: design exploration.** Nothing implemented. This captures the shape
> and the seams so future-us can build it in one direction rather than
> re-deriving it. The concrete realization of "a custom command interface" — the
> thing `tui-from-repl.md` gestures at abstractly.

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
QSql/QObject/syscall bindings that already exist). Its public surface mirrors
the `repl` core 1:1, so the *same* front-ends drive it:

| `repl` core | `cli` framework |
|---|---|
| `evaluate(src)` | `dispatch(line)` — parse + exec against the current path → output |
| `complete(text, cursor)` | `complete(line, cursor)` — context-sensitive candidates |
| `signature(text, cursor)` | `help(line)` — context help text |
| (implicit `> `) | `prompt()` — the path-aware prompt string |

That parallel is the load-bearing insight: **any front-end that can host the
REPL can host the CLI** by swapping those four calls. The cooked-mode reader,
the Tui line front-end, and (later) a full-screen TUI modal are all
pre-existing hosts — see `tui-from-repl.md`.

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
}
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

## Sequencing — explorer first

1. **Explorer** — tree, navigation, path-aware prompt, `print` (table), context
   `?`/Tab completion, Array backend. Already a usable config browser, and it
   de-risks the tree + completion engine before any mutation.
2. **CRUD** — `add`/`set`/`remove`/`enable`/`disable`/`find`, schema validation.
3. **Backends** — SQL, then QObject (meta-object), then live-system.
4. **`export`/`import`** round-trip + `/js` interop with `repl.evaluate`.
5. **Full-screen TUI host** (the `tui-from-repl` modal) — colored `print`,
   candidate menus, detail panes. The line front-end covers 1–4.

## Open questions

| # | Question | Notes |
|---|----------|-------|
| 1 | Backend seam shape | The `list/get/add/update/remove` interface above; sync vs async — SQL/array are sync, a network/filesystem provider may not be. |
| 2 | Async completion | `complete` may need `backend.list()` to finish item-name values; the Tui front-end's `complete` contract is currently synchronous. Sync-only v1, or extend the contract? |
| 3 | Schema declaration DSL | Terse (`{ ssid: 'string', band: ['2g','5g'] }`) vs verbose object literals; how custom completers/validators/`find`-indexable flags attach. |
| 4 | Module home | Pure-JS module, no C++/dlopen — peer to `lib/test.js` (`require('qorejs/cli')`), start in `examples/` and promote. Confirm the load path. |
| 5 | Selector grammar | Number/name/list/range/`find`/wildcard — full RouterOS set v1, or index+name first? `find` expression syntax (and/or, comparisons). |
| 6 | REPL interop shape | `/js` verb delegating to `repl.evaluate` (CLI hosts REPL), the CLI as a REPL dot-command/modal (REPL hosts CLI), or both? §`tui-from-repl`. |
| 7 | `export` format | Emit qorejs that rebuilds the tree, or the CLI's own command syntax? Round-trip fidelity for each backend. |
| 8 | Coloring / formatting | `print` tables + detail views via the existing styled-text/painter, or plain ANSI? (TUI host only; line host is plain.) |
| 9 | Referential integrity | `set interface=foo` where `foo` must exist — validate cross-node refs; ordering of operations. |
| 10 | Permissions / levels | RouterOS has user levels; out of scope v1? Worth a seam even if unused. |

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

## Related

- **`tui-from-repl.md`** — this is the concrete "custom command interface" that
  doc gestures at. Its approaches #2 (`.foo` dot-commands) and #3 (modal TUI)
  are two *hosting strategies* for an instance of this framework; the framework
  itself is front-end-agnostic. Family diagram lives there.
- **`interactive-hosting.md`** — the CLI is another front-end-agnostic command
  core over the runtime, a sibling to `repl`. The CLI↔REPL interop (`/js` ↔
  `repl.evaluate`) is the "command prompt that launches a JS REPL" (reverse
  pattern) meeting the forward pattern in one process.
- **The `repl` core** (`lib/qore-runtime/repl.*`) — the API this framework
  mirrors and (via `/js`) delegates into; its meta-object walk is the basis for
  QObject-backed nodes.
