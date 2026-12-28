# WUI client spec — the contract a renderer implements

Status: SKELETON (2026-10-07) — spike 1 of `plans/028-wui-native-client.md`.
Purpose: describe the Wui vocabulary, wire protocol and client profile as a
contract INDEPENDENT of the browser client's implementation, so any client
(browser today, native remote client / local host per the plan) implements
the spec, not the web client's behavior.

Two halves:

- **Generated** — the element/prop/event inventory. Source of truth is
  `lib/wui/wui-schema.json` (itself shipped to every client as the `schema`
  frame, so the client holds no table of its own). This doc does NOT
  duplicate it; §1 records the semantics the schema cannot express.
  Regenerate expectations after schema edits by re-reading the schema —
  there is no build step for THIS file; keep it honest by hand.
- **Hand-written** — semantics, hard rules, wire behavior, client profile
  (§§1–4). Everything below was verified against `lib/web/wui.js` (client)
  and `lib/wui/wui-sync.cpp` (host) on 2026-10-07 unless marked UNVERIFIED.

## 1. Vocabulary semantics

### 1.1 Base props (every element)

| prop | type | semantics |
|---|---|---|
| `text` | string | A leading text node, before `html` and the children; a change touches only that node. `""` and `0` are sent and applied (unset = absent, 020-wui.md §9.17). |
| `html` | string | Inline markup, after `text` and before the children. **The client sanitizes it**: a frame carries the string as the document wrote it, so a client that applies it verbatim lets data run as markup. Allowed is what [Inline markup](README.md#inline-markup-html) lists. The server sanitizes only the HTML of the first paint. |
| `classes` | list | Class list. Web client maps to DOM `class`; a native client maps to its style-role names. |
| `visible` | bool, default true | Inline show/hide (`display:none` on web) — never an attribute, never removal. |
| `title` | string | Advisory tooltip text (attr). |
| `tabIndex` | var | Focus order. |
| `css` | map | Inline style declarations — **in-profile CSS only** (§4.2). |
| `attrs` | map | Extra attributes, server-discretionary escape hatch. Native clients may ignore unknown attrs (spec-marked web-only if used). |
| `hook` | string | Name of the client hook instance bound to this node (§3.3). |
| `styles` | list | Stylesheet URLs this element needs; merged into `<head>` before `Page.stylesheets`. |
| `scripts` | list | Client script URLs; each loaded once when first named, never removed. |

### 1.2 Page (the root)

`stylesheets` (list, applied to the document, after element `styles`) and
`scripts` (list, document-level client scripts). No other props; the page
node's `ins` targets the document root.

### 1.3 Elements

Inventory + per-element props/events: see `lib/wui/wui-schema.json`
(75 elements on 2026-12-28: structure, text, lists, tables, `A`, `Img`, forms,
`Dialog`, `Details`, and SVG). Two names differ from the DOM: `Label.htmlFor`
is the attribute `for`, `Form.submitted` the event `submit`.

Semantic notes the schema cannot carry:

- **Write-back props (`owned`)**: `Input.value`, `Input.checked`,
  `Textarea.value`, `Select.value`. While the user edits, the CLIENT is
  authoritative; the document receives changes via `set` frames
  (§2.3, §2.4).
- **Deliberate server write wins**: a `prop` frame carrying an `epoch`
  cancels any pending client write-back for that prop (§2.2).
- **Only what the user did is written back** (`set`), never a difference
  between the control and the document: a platform shows some values its own
  way (a slider's steps, an option that is not there). Sent again after a
  reconnect: what the user did last, unless a later `pong` or a server write
  settled it.
- **A `Select` shows its `value`** also when options come, go or change
  later; blank when no `Option` has it.
- **A radio button turned off by another one** is written back as well
  (`checked: false`), before the one turned on.
- **`Input.type` is an enum** whose wire values are the lowercased schema
  names (`"text"`, `"checkbox"`, …); defaults to the first value.
- **`Dialog` has NO `open` prop** — modality is an imperative per-viewer
  action driven by the `modal` frame (§2.2), never document state.
  `cancelled` is informational (no default-action suppression beyond the
  standard rule); `closed` is the truth (Escape, close button, `close()`).
- **Events relay only when the document listens** — an event exists on the
  wire only if the app attached a handler (`ins` `listen` list, replaced by a
  `listen` frame when handlers come or go).
- **Default actions**: a handled `click`, `submit` or keyed event belongs to
  the document, not the platform — the client suppresses the platform
  default. For a `click` only the element's own: a control inside it (`A`,
  `Button`, `Input`, `Select`, `Textarea`, `Label`, `Summary`) does what it
  does, and the element gets its `clicked` as well; a checkbox or radio
  button always ticks, and its `checked` arrives before the `clicked`. A
  click on a `Label` counts once. Keys that go to an input method are not
  relayed. UNVERIFIED for native platforms (what "default action" means
  outside a browser needs per-host wording).

### 1.4 Keyed reconciliation (`Repeater`)

Child-list diffs follow `lib/keyed-list/keyed-list.h`: new keys are matched to
old keys; a kept row whose index changed is a MOVE (`mv`), unmatched new
rows are CREATE (`ins`), unmatched old rows are DESTROY (`rm`). Duplicate
keys are resolved by the sender before reconcile (warn, last wins).
The algorithm is pure and host-free — a native client may reuse it verbatim.

## 2. Wire protocol

Transport: one WebSocket (or TLS) per viewer; all frames are JSON, `t` is
the discriminator. One viewer = one peer = one `Session`-equivalent,
entitled to resume/grace, per-viewer projection under `--broadcast`, and
Router routing. A client is a peer — never "a browser minus the browser".

### 2.1 Connection lifecycle (server → client)

| frame | carries | meaning |
|---|---|---|
| `session` | `id`, `resumed` | Viewer identity. `resumed` + matching id ⇒ adopt-and-patch resume is possible. |
| `schema` | `schema` | The vocabulary table (§1 inventory). First meaningful frame; client derives per-tag prop/event specs from it. |
| `env` | `route?`, `media?` | Client role assignment. Client must reply `env` with `loc` (if routed) and `bp` (if media). Media reassignment mid-session: client answers `bp`. |
| `reset` | — | Document boundary: a resumed session re-dumps the SAME document (same ids) — client pools the tree and patches (adopt-and-patch); otherwise starts from nothing. |
| `ready` | — | Dump complete; client unfreezes, runs hook `ready`/recovery. |

Order: `session`, `schema`, `env`, …`ins` dump…, `ready`.

### 2.2 Document ops (server → client)

| frame | fields | meaning |
|---|---|---|
| `ins` | `id`, `tag`, `parent`, `index`, `props`, `epochs`, `listen` | Create (or adopt) node; place at `index` among the parent's element children. `listen` names the events to wire. |
| `rm` | `id` | Destroy node. Under per-viewer projection, reaches whoever HAD it. |
| `mv` | `id`, `parent`, `index` | Reposition. Index is per-peer under projection. |
| `prop` | `id`, `name`, `value`, `epoch?` | Apply prop. With `epoch`: deliberate server write — cancel that prop's pending write-back, record the epoch. |
| `listen` | `id`, `listen` | Wire exactly these events from now on. A frame for an event that was just unwired is dropped, not refused. |
| `focus` | `id` | Focus the node. |
| `modal` | `id`, `show` | Per-viewer modality: show/close a `Dialog`. Stale (unknown id / non-dialog) frames are dropped; never fatal. |
| `push` | `id`, `name`, `data` | Deliver a push message to the node's client hook (§3.3). |
| `nav` | `href`, `replace?` | Client-side navigation (router). |
| `back` | — | History back. |
| `pong` | — | Answer to a `ping`: the server is there, and has handled every frame sent before it. |

### 2.3 Client → server

| frame | fields | meaning |
|---|---|---|
| `set` | `id`, `name`, `value`, `epoch` | Write-back of an `owned` prop. `epoch` = the epoch last seen for that prop (0 if none). Answered with a `prop` that has a new `epoch` only when the document did not keep the value (a handler corrected it, or the control cannot have it). |
| `ev` | `id`, `name`, `args` | Event fired; `args` filled by the named extractors (§3.1) in schema order. |
| `env` | `loc?`, `bp?` | Reply to server `env` (§2.1). |
| `loc` | `href` | Router location change (routed clients only). |
| `bp` | `index` | Breakpoint/media index change. |
| `ping` | — | Is the server still there? Sent at `ready`, after 10 s of silence, and while a `set` is unconfirmed. No `pong` within 5 s: treat the connection as closed. |
| `hook` | `id`, `name`, `data` | A client hook's `emit(name, data)`: `data` is JSON, `null` when there is none. |

### 2.4 Hard rules (every client, no exceptions)

1. **Flush before event.** Every pending write-back, on every node, is sent
   BEFORE any `ev` (or hook emission): the user's edits happened before the
   click, so they must reach the document first — a Save button must not see
   a field a debounce interval late. (`_flushAll` in the web client.)
2. **Write-back debounce is client-local**; 150 ms by default
   (`debounce`), none for ticks and choices. Debounce never reorders against
   rule 1.
3. **Epoch conflict**: server `prop` with `epoch` beats a racing client
   write-back — client cancels its pending `set` for that prop.
4. **Modality is a per-viewer action** — the `modal` frame routes to the
   acting peer; there is no `open` prop.
5. **Events only for listened names**; the client wires nothing the document
   did not ask for.
6. **Server HTML is first paint only** (web): hydration re-applies every prop
   from the embedded frames. Native clients have no SSR equivalent — the
   frame dump IS the paint.

## 3. Client profile — what a client must implement

### 3.1 Event extractors

Event args are filled from named extractors, in schema order: `value`
(string), `checked` (bool), `open` (bool), `key` (string), `modifiers` (int bitmask:
shift 1, ctrl 2, alt 4, meta 8). A native host maps its own input (e.g. Tui
`KeyEvent`) onto these — the mapping table for non-DOM input is an open
spec item (see `plans/028-wui-native-client.md` §9 spike 1 exit).

### 3.2 Language floor (`Element.scripts`, `Page.scripts`)

Client scripts run in the browser's JS or in V4 (portable client library).
The floor is V4: **no `async`/`await`, no object spread**; arrows, template
literals, `?.`, `??`, array spread are fine. The floor binds ONLY documents
that want native-client parity — a browser-only document is free to use
anything a browser parses. To keep divergence visible anyway, the serve-web
host syntax-checks (parse, don't run) every client script at load and warns
on out-of-floor syntax — advisory, silences with `QOREJS_WUI_FLOOR=off`.
The floor widens with Qt bumps; re-probe.

### 3.3 Client hooks

`Element.hook` names a hook instance; the client library calls its
lifecycle (`mounted`, `updated`, …) and delivers `push` frames to its
`received`. The hook API is part of this spec's surface but its full shape
is UNVERIFIED here — enumerate from `lib/web/wui.js` before relying on it.

### 3.4 CSS profile

`Element.css` (map) and stylesheets carry CSS. Write-once requires a
restricted profile: flat declarations over the vocabulary's own prop surface
(box model, colors, typography, flex) + a short state-selector list.
**Property list: TBD** — drafting it is the next spec task (it sizes the
native clients' style parser). Out-of-profile CSS is web-only and must be
spec-marked in the change that introduces it.

### 3.5 Web-only surface (spec-marked, native clients may skip)

`attrs` values unknown to the spec, SSR HTML, `Page.stylesheets` beyond the
CSS profile, media queries (`env.media` breakpoints — native hosts define
their own), history (`nav`/`back` — native hosts route or drop).

## 4. Spec bugs found while writing (web client vs rules)

None found during the skeleton pass — the schema's self-documentation and
the client's comments agree. Deeper verification (each extractor, epoch
edge cases, adopt-and-patch recovery paths) is future spec work; this
section stays as the accumulating divergences list.
