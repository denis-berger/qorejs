# CLI → Wui projection — the third front-end over `lib/cli.js`

> **Status: slices 1–2 LANDED (2026-10-03) — the `ids` selector (§4.1) and the
> read path (the `CliWeb` module); slices 3–4 open.** The last open item of
> `plans/hierarchical-cli.md` (§Projections, step 6's "Wui projection
> remains"). WUI rung 1 + rung 2 slices 1–2 have landed (`plans/wui.md` §11), so
> nothing upstream blocks it. It is also the first real app built on WUI
> outside `examples/wui/`, so a second goal is to find what the vocabulary is
> missing (`wui.md` §9.2/9.3/9.11/9.12 are parked "until real apps force them").

## 1. Goal

An embedded box declares its command tree **once** and gets three front-ends:
the line CLI (`cli.runTui`), the terminal admin view (`cli.runView`,
`lib/cli-view.qml`), and a **web admin page** served by
`qorejs --serve-web`. The web page covers the same ground as `cli-view.qml`:
tree navigation, a table per resource/singleton, set/add forms driven by the
schema, live refresh. It also adds what the TUI lacks: `remove`, custom verbs,
deep links and multiple users.

The projection table already in `hierarchical-cli.md` is the spec:

| Model concept | Wui projection |
|---|---|
| Container | `Nav` sidebar of links; the cli path *is* the URL (`#/interfaces/ether`) |
| Resource + `print` | `Table`/`Thead`/`Tbody`, rows from `exec('print')` through a keyed `Repeater` |
| `add` / `set` + schema | `Form`, one widget per field type (below) |
| Singleton | the same form, pre-filled, as the page body (no table) |
| Selector | row buttons carry the row's **id** (§4.1), never an index |
| `?` help | the node's `help` text + field list in a side `P`/`Pre` |
| custom verb | a `Button` per verb; the envelope's `text` goes to an output `Pre` |

Field type → widget (same rules as `cli-view.qml`): string → `Input`,
int/float → `Input { type: Input.Number }`, bool → `Input { type:
Input.Checkbox }`, enum → `Select` + `Option`s, readOnly → shown and
`disabled`, and left out of the submit. Only dirty fields are submitted (the
`cli-view.qml` rule, for the same reason: echoing the whole row would re-fire
every NOTIFY and overwrite a concurrent edit).

## 2. Shape (recommended decisions)

### 2.1 The document builds the core, not the host

`--serve-web` gives every tab its own `Session` engine, and a `QJSValue` never
crosses engines (tui-remote §7.3 rule a). So there is no `cli.serveWeb(core)`
mirroring `runView`. The **served document builds its own core** in
`Component.onCompleted` through `require` (the session engine has it, and its
root dir is the document's directory: `session.cpp` `setRootDir`). This is
exactly what `examples/device/cli-app.qml` already does. Consequences:

- **Per tab (default):** every tab builds its own core. Backends over external
  state (sql, qobject over a real device object, `live` over `/proc`) show
  shared truth. An `arrayBackend` demo holds per-tab state, like TodoMVC.
- **`--broadcast`:** one document and one core for every viewer. One user's
  write reaches every other viewer through ordinary bindings. No
  `subscribe` is needed for that.
- Cross-tab freshness for pull-only backends (array/sql/live have no
  `onChanged`) is the TUI's `pollMs` story: the same opt-in poll `Timer`.

### 2.2 A pure-QML `CliWeb` module (the `LogView` precedent)

`lib/cli-web/` holds a `qt_add_qml_module`, `URI CliWeb`, and zero C++: one
`CliView.qml` rooted at a Wui `Div`, composing Wui elements. It never
`require`s `cli.js`. It only calls the core's public surface
(`root`/`node`/`exec`/`subscribe`), so it is installable and depends only on
`Wui`. Usage:

```qml
import QtQml
import Wui
import CliWeb

Page {
    id: page
    title: "box admin"
    Router { id: router }
    property var core: null
    Component.onCompleted: {
        var cli = require(String(Qt.resolvedUrl("../../lib/cli.js")).replace("file://", ""))
        page.core = require("./admin-tree.js").build(cli)
    }
    CliView { core: page.core; path: router.path; readOnly: page.principal === "viewer" }
}
```

`CliView` API: `core`, `path` (bound from the doc's `Router`; the view stays
router-agnostic, so a doc may use hash or `Router.Path` mode), `linkPrefix`
(`"#"` default, `""` for Path mode), `readOnly`, `pollMs`, and `verbs:
"all"|"none"|[names]` (default `"all"`).

Rejected alternatives:
- `lib/CliView.qml` via `import "../lib"`. That works only from a source
  checkout and isn't installable.
- A C++ element. Nothing here needs C++.

### 2.3 The view calls `exec`, never `dispatch`. This is a security boundary

The panel drives the **model layer only** (`core.exec(path, verb, opts)`). It
never goes through the line grammar. That makes `js` (a grammar verb that
evaluates arbitrary JS in the session engine) unreachable from the browser by
construction. The same goes for `import`: it replays lines through `dispatch`,
so a crafted import could contain `js` lines. `export` is safe (it only reads)
and is offered as a download-free `Pre`. `import` is **off** and not offered
in v1.

### 2.4 `readOnly` is real enforcement, not cosmetics

In WUI the DOM is a server-side tree. A browser can only fire whitelisted
events on elements that exist (§9.9b rules 1–7). If `readOnly` means the
edit/add/remove/verb controls are never *created*, a hostile client has
nothing to click: hiding the control is the access check. The doc chooses per
`Page.principal` (`remote-authz.md` principals = roles). Finer-than-node rules
(read-only per field, per verb) wait for a real need, through the `verbs` list
plus a per-node `filter` callback if needed.

## 3. Live refresh

Same three sources as `cli-view.qml`:
1. `core.subscribe(path, refresh)` for push backends (qobject NOTIFY).
2. Re-reading after the view's own write.
3. An opt-in `pollMs` `Timer`.

The table model is the raw `exec('print').items` array, keyed by `id`
(`Repeater { keyField: "id" }`). Under §11.7's identity rule, an untouched row
costs nothing. A re-print produces fresh objects, though, so the sync core's
**value dedup** (§11.7 b) is what keeps a poll from becoming a full frame
storm. That is worth one test (§6).

Bool cells get a `classes: ["on"]`/`["off"]` tint (the green/red of open-q #8,
via CSS, not hardcoded colours).

## 4. Core changes needed (small, in `lib/cli.js`)

### 4.1 An id selector — needed for correctness

Today `set`/`remove` take an **index** into `session.lastPrintOrder`, or a
**name** matched by `nameField`. In a browser both are wrong:
- An index goes stale whenever the list changes between the user's view and
  the click. Push, poll, another `--broadcast` viewer, or another tab on a
  shared backend can all change it.
- A name need not be unique, or present at all.

Add `opts.ids: [id, …]` to `execSet`/`execRemove`. It is an exact match on
`String(item.id)` against `backend.list()`, and a missing id returns `{msg:
"row no longer exists"}`, never a neighbour. Same envelope. The line grammar
is unchanged: ids are opaque and not something to type.

`cli-view.qml` has the same latent race: it uses `String(tbl.currentIndex)`
after a re-print. It switches to `ids` in the same slice.

### 4.2 Typed custom-verb params (an open question: decide in slice 3)

`cli.verb(name, run, params, help)` takes `params`, but the framework never
reads it (rtt-cli passes `[]` and parses `opts.args` itself). For the web
there are two options:
- **(a)** If `params` is schema-shaped (`normalizeSchema`-able), render a form,
  submit as `opts.params`, and validate with `validateParams`. Otherwise, a
  bare button.
- **(b)** Bare button plus one free-text "args" `Input`, split like the line
  grammar into `opts.args`/`opts.params`.

Leaning (a) + (b) fallback. (a) gives verbs the same typed-validation story as
`set`.

### 4.3 Not changed

The envelope, `subscribe`, and the backends.

Async verbs written against the line host's out/hold/finish HOST object
(rtt-cli's `tap`/`exec`) are **out of v1**. The panel shows only the immediate
envelope. A web host object (stream into the output `Pre`) is a follow-up,
once a real verb wants it.

## 5. Open questions

1. **`--broadcast` + navigation.** Under broadcast the document is shared;
   `Viewport` stays at its fallback (dashboard notes). Need to check what a
   shared `Router` does with N peers on different URLs. If navigation is
   shared state, CliView under broadcast navigates every viewer together. In
   that case: document that it's per-tab only, or keep the selected path
   per-peer (does WUI have per-peer state at all? It doesn't, today).
2. **Installing `lib/*.js`.** Nothing installs `cli.js`, so an installed
   qorejs can host `CliWeb` but a doc can't `require('cli.js')` outside a
   source tree. `/usr/lib/qorejs/js` is already on the require search path.
   Installing `lib/cli.js` (+ its helpers) there would fix it for every cli
   front-end, not just this one. Small, but separate.
3. **Styling.** Stylesheets come from `--web-root`, and the module can't ship
   one through that path. v1 uses semantic markup plus stable class names, and
   an example `cli.css`. Should the Wui `Page` gain module-provided assets
   (served from qrc like `/_qore/`)? That's a vocabulary finding to record, not
   to build here.
4. **Confirm before remove.** Wui has no dialog element. v1 uses inline
   per-row confirm state ("remove?" → yes/no buttons on the delegate). The
   delegate survives re-prints, by the keyed Repeater.

## 6. Tests

All in the existing WUI harness (`tests/tui/test-wui-rung1.sh` style:
`wui-dom-check.js` runs the real `wui.js` against the fake DOM in qorejs):

- `wui-dom-check.js cli` against `tests/tui/fixtures/cli-web.qml`. It builds a
  tree with array, qobject and singleton nodes plus one custom verb, and
  checks:
  - the nav renders the containers;
  - a deep link (`#/a/b`) lands on the node;
  - table rows equal `print`;
  - set submits only the dirty field;
  - a validation error renders on its field;
  - add appends a row;
  - remove with confirm drops exactly the clicked id even after the list was
    reordered underneath it (the §4.1 regression);
  - a verb's text reaches the output;
  - a direct JS write to the qobject updates the cell with no user action
    (push).
- `cli-hostile`: a raw client against `readOnly: true`. Every write path must
  be absent: event frames for non-existent edit nodes are refused (§9.9b).
- `tests/test-cli.js`: `ids` selector cases (hit, missing id, mixed with an
  index selector, rejected).
- A poll-storm check: `pollMs` over an unchanged array backend sends **zero**
  `prop` frames after the first dump.
- Optional: the Chrome smoke over CDP renders the fixture and submits one form.

## 7. Slices

1. **Core prereq** *(LANDED 2026-10-03)*: `opts.ids` on `set`/`remove`
   (`resolveIds`/`resolveTargets` in `lib/cli.js` — exact `String(id)` match, a
   missing id fails the whole call, `ids`+`selector` together rejected, dupes
   collapse); `cli-view.qml` takes the row's identity from `tbl.currentItem.id`
   (what the user sees), pre-fills by id, submits `ids`. Tests: 9 cases in
   `tests/test-cli.js`; `tests/fixtures/cli-view-headless.js` #3 (a row deleted
   above the cursor without a redraw — fails 4/4 checks on the old code: the
   form pre-filled AND wrote the neighbour).
2. **Read path** *(LANDED 2026-10-03)*: `lib/cli-web/` — a pure-QML `CliWeb`
   module (the LogView packaging: `qt_add_qml_module`, zero C++) holding one
   `CliView.qml` over `Wui` elements; API `core`/`path`/`linkPrefix`/
   `readOnly`/`pollMs` (+ `verbs` declared, consumed by slice 3). Nav = plain
   `<a>` links (the cli path IS the URL; hash or Path mode via `linkPrefix`),
   resource/singleton = keyed-Repeater table over `exec('print')` (bool cells
   carry `on`/`off` classes — tint by CSS), container = child link index, help
   pane = `core.help(path)` in a `Pre`; refresh via `subscribe` push + opt-in
   poll. Fixture `tests/tui/fixtures/cli-web.qml` (array/live/qobject +
   singleton + custom verb; the doc builds its own core by `require`); tests
   `tests/tui/test-wui-cliweb.sh` — `wui-dom-check.js cli` (deep link, nav,
   table=print, tint, help, stale link, push, and the poll-storm check:
   pollMs=200 over an unchanged backend sends ZERO frames after the dump) and
   `cli-hostile` (viewer principal via login cookie: readOnly = zero
   button/input/form/select/textarea in the DUMP — never created, §2.4 — plus
   a forged event on a non-listening node ignored). Findings: (a) a plain QML
   `QtObject` has NO default property, so a `Timer` cannot nest inside it —
   the fixture's push Timer sits beside it; (b) `visible: false` is an inline
   `display:none` (§9.4a), so the table pane HIDES on a container node instead
   of leaving the stale table drawn — asserted in `cli` mode.
3. **Write path:** set/add forms, field errors, remove with inline confirm,
   custom verbs (settle §4.2), export `Pre`. Rest of the `cli` mode.
4. **Example + docs:** `examples/wui/cli-admin.qml` over a tree mixing
   `/proc` (live), a sql resource and a qobject singleton, plus
   `examples/wui/web/cli.css`. Also a `docs/wui/` page,
   `hierarchical-cli.md` step 7, and a CLAUDE.md entry. Record every
   vocabulary gap hit on the way (§5.3 and anything else) in `wui.md` §9.
