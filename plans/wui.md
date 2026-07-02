# WUI — web apps written in QML

> **Status: design exploration.** Nothing implemented. Captures the
> 2026-07 discussion: why a browser-targeted QML widget set is the same
> move as `Tui`, which architecture makes it real, and what the vocabulary
> should be. The TodoMVC sketch (§7) is the working vocabulary test.
> Written to be readable by a non-web engineer — §2 is a primer on what
> the browser platform actually is.

The idea: a **third QML widget world** — `import Wui` — whose render target
is the browser DOM, the way `Tui`'s target is a terminal cell grid and
QtQuick's is a GPU scene graph. NOT a QtQuick reimplementation for the web
(qmlweb tried that and died); the durable asset is the **language** —
bindings, signals, component files, the property system — pointed at the
web's native vocabulary.

## 1. Why QML for web apps at all

A web developer's mental model of a modern app has three pillars:
**components**, **reactive state**, and **the platform (HTML/CSS/DOM)**.
QML natively has the first two, arguably better than the web does:

- a `.qml` file is a component with typed props (≈ React component);
- property bindings are reactive state without ceremony — no `useState`,
  no re-render model; bindings *are* what `signal`/`computed`/`useEffect`
  approximate;
- signals are events.

The modern JS framework industry exists to bolt onto JavaScript what QML
has as language primitives. **Design rule that falls out: WUI supplies
only the third pillar — the platform — and gets out of the way.**

Elevator pitch: *"React's component model and Svelte's reactivity as
language features, rendering real HTML, no build step."*

## 2. The browser platform — a primer

What does "the browser" consist of, for a reader who has never written a
web app? "Render target is the DOM" is accurate but incomplete; the
platform is several distinct surfaces:

### 2.1 HTML and the DOM — structure and content

A page is delivered as **HTML**, a markup document of nested elements
(`<div>`, `<p>`, `<a href=...>`, `<input>`, `<button>`…). The browser
parses it into the **DOM** (Document Object Model): a *live object tree*
where every element is a mutable object — JS can create nodes, reparent
them, change attributes, and the page re-renders accordingly. The DOM is
to a web app what the `TuiItem` tree is to a Tui app. "Rendering to the
DOM" means: you make things appear by mutating this tree; the browser
owns paint entirely.

### 2.2 CSS — styling and layout

**CSS** is a separate declarative language (technically its own object
model, the CSSOM) that maps *selectors* (element names, `class`
attributes, tree patterns) to *style rules* (colors, fonts, spacing,
layout). Layout is part of styling: an element becomes a flexbox
container by having `display: flex` — and Yoga, Tui's layout engine, is
literally Facebook's C++ port of CSS flexbox, so Tui's layout property
names ARE CSS property names. Apps drive CSS three ways: inline per-node
styles, `class` attributes resolved against stylesheets, and external
`.css` files (how design systems like Tailwind ship). All three routes go
*through* DOM attributes — which is why §5.2's styling tiers all reduce
to DOM writes, and DOM + CSS is the whole rendering story except for:

### 2.3 Canvas / WebGL / WebGPU — the imperative island

A `<canvas>` element is a DOM node, but its *contents* are not: it is an
imperative drawing surface (2D paths/text/images, or GPU shader
pipelines) driven by JS draw calls. Games, charts, maps live here. A DOM
tree-sync can *place* a canvas but cannot *paint into* it — painting is a
call stream, not state. This is the one rendering surface a tree-sync
does not cover (see §2.6 bucket 4 and open question §9.11).

### 2.4 The Web APIs — capabilities, not rendering

A large grab-bag of JS-callable APIs with nothing to do with rendering:

- **Networking**: `fetch` (HTTP requests), WebSocket (persistent
  bidirectional connection), WebRTC (peer-to-peer audio/video).
- **Storage**: `localStorage` (key/value), IndexedDB (a client-side
  database), cookies.
- **Navigation**: the History API — the URL bar, back/forward buttons,
  and how single-page apps fake multi-page navigation without reloading.
- **Device/user capabilities**: geolocation, clipboard, notifications,
  camera/microphone, audio playback/synthesis, fullscreen, Web
  Bluetooth/USB.
- **Background execution**: Web Workers (threads), Service Workers
  (offline caching, push messages).

Note the browser security model shapes several of these: a page cannot
freely call arbitrary hosts (**CORS** restricts cross-origin `fetch`),
cannot open raw TCP sockets (hence WebSocket, §8), and must ask user
permission for device capabilities.

### 2.5 Events — input

User input (click, keypress, scroll, touch, focus) arrives as **DOM
events** dispatched to the element under the cursor / with focus, bubbling
up the tree. This surface is DOM-adjacent by construction, so a tree-sync
covers it naturally: events map to QML signals.

### 2.6 The four buckets — why this taxonomy is friendly to WUI

Under option C (§3) the app's logic runs on the server, which sorts the
surfaces above into four buckets with different answers:

| # | Bucket | Surfaces | WUI answer |
|---|--------|----------|------------|
| 1 | **Rendering** | DOM + CSS | the tree-sync — this is the "render target" claim, accurate for this bucket |
| 2 | **Input** | DOM events | signal relay + client-authoritative interaction state (§4) |
| 3 | **Made irrelevant by the server** | `fetch`, storage, workers | the app runs next to `Fs`, `Sql`, NAM, `Process`, Worker — no IndexedDB when you have SQLite, no CORS when the server calls NAM. A whole tier of Web APIs exists to compensate for being trapped in a browser; option C isn't trapped |
| 4 | **Genuinely client-side capabilities** | geolocation, clipboard, notifications, audio, camera; Canvas | dedicated **client-homed proxy elements** (below); Canvas is the hard case → §9.11 |

Bucket 4 is tui-remote's homed-object model **with the arrow reversed**:
a `Geolocation {}` element is a non-visual object *homed on the browser*,
streaming its state into the server-side document — the mirror image of
`SystemInfo` homed on the device. Same mechanism, opposite home. These
elements grow one by one as examples demand them (the standing
"extend the framework, don't work around it" rule); none are v1.

## 3. The engine fork — where does QML run?

There is no QML engine in a browser, so three options:

| | Engine location | Client weight | qorejs role | Verdict |
|---|---|---|---|---|
| **A** | Qt for WebAssembly (emscripten; WUI items hold DOM nodes via `emscripten::val`) | multi-MB compressed, slow first paint | wasm-qorejs *is* the client | **second host, not rival** (§3.1) — same `Wui` vocabulary with the engine shipped to the other end; deferred, not rejected. (Canonical's QML-in-browser effort is in this family.) |
| **B** | reimplement QML in JS (qmlweb) | light | none | split verdict (§3.2): runtime interpreter = dead end (qmlweb); **B′ compile-to-JS = credible deferred alternative to A** |
| **C** | **server-side qorejs; browser is the renderer** | ~tens of KB of hand-written JS | **the host** | **chosen focus — the starting home (§4.1)** |

**Option C** is the Phoenix LiveView / Blazor Server architecture: the
document runs in a headless qorejs process; WUI elements are plain
server-side QObjects (property bags + signals — no painting, no layout);
a sync layer relays the instantiated tree and every property NOTIFY over
a WebSocket; a small framework-free JS runtime in the browser materializes
nodes as DOM elements, patches on updates, and sends DOM events back as
signal emissions, where `onClicked` handlers run.

Honest cost of C: **every piece of logic is a round-trip.** Fine on a LAN
talking to a CM4 (the qorejs niche); felt over the internet. Discrete
actions (click, submit) tolerate an RTT; continuous interaction (typing,
scroll, hover, animation) must be browser-local — same authority split as
`tui-remote.md` §9.4.

### 3.1 Option A revisited — a second host for the same module

"Execute the QML in the browser" is not a different framework, it's the
same `Wui` module under a different host. Concretely: compile a trimmed
qorejs host — QtCore + QtQml + `Wui`, nothing else — to WebAssembly with
emscripten. Because qorejs deliberately links only Core+Qml, this is the
cheapest possible Qt WASM build: no QtGui, no QtQuick, no platform
plugin, since painting is the DOM's job. Each Layer-1 item then holds a
real DOM node directly via `emscripten::val` (emscripten's C++ handle to
a JS object — `QJSValue` pointed at the browser's world); property
setters write the DOM in-process, DOM events call back as signal
emissions. The sync layer collapses to nothing. Structurally identical
to `Tui`: item tree + in-process render target.

What flips relative to C: the whole §9.1a race apparatus evaporates
(no wire → no echo, no epochs; continuous interaction and even QML-timer
animation are fine); bucket 4 inverts pleasantly (geolocation/clipboard/
Canvas become local calls — §9.11's hard case becomes trivial); but
bucket 3 flips back *against* you (no `Fs`/`Sql`/`Process`/raw TCP —
back to `fetch`+CORS+IndexedDB, so device-touching apps need a server
half anyway); and the costs are real (multi-MB payload, pthreads/
SharedArrayBuffer for Worker, static linking — no dlopen'd `Qore.*`).

Sweet spot: the complement of C's — genuinely client-side logic, offline
tools, canvas-heavy visualization, latency-intolerant interaction.
The design obligation it imposes *today* is cheap and singular: keep
Layer-1 items' render side behind a small backend interface (property
bag → wire relay under C; `emscripten::val` → DOM under A), so the WASM
host later slots in under the same module — the same seam
`tui-terminal-abstraction` proposes for Screen. A class-design decision,
not an implementation effort; everything else about A is deferred.

### 3.2 Option B split — compile-to-JS is not qmlweb

The table's "B is a dead end" conflates two flavors. What died (qmlweb)
was the *maximal* one: a runtime QML interpreter in JS chasing the whole
language spec plus QtQuick, forever behind Qt. There is a narrower
flavor, **B′: compile QML to plain JS** (ahead of time or at load),
targeting a small hand-written runtime — the Svelte model (Svelte is a
web framework that is really a compiler emitting plain JS with
reactivity baked in; B′ is that with QML as the input language).

The insight making B′ plausible: the JS *inside* a QML document
(`page.count++`, binding expressions) needs no engine at all — the
browser's own JS engine runs it. What must be reimplemented is only the
QML runtime around it, three parts of very unequal difficulty:

1. **parser** — `Button { text: "+1" }` → instantiations; mechanical;
2. **property system** — typed properties + change notification;
   fakeable in JS via getter/setter interception (how Vue works);
3. **binding machinery** — evaluate with instrumented getters, record
   which properties were *read*, subscribe, re-run on change. Vue/MobX
   already reimplemented exactly this trick in JS; proven feasible.

Scoped to Wui's small owned vocabulary (no QtQuick to chase), that's a
bounded artifact weighing tens of KB — two orders of magnitude lighter
than A's WASM engine.

The cost that remains, merely shrunk: **a second implementation of QML
semantics**, where every divergence is the worst kind of bug — same
document, different behavior per home. Concretely: scope/`id`
resolution rules must match V4 exactly; the two JS dialects differ (V4
on 6.8 rejects `async`/`await`, quirk #2, while the browser accepts it —
a document could work in the browser home and fail on the device, poison
for "same QML, pick your home"; the compiler must enforce the
V4-compatible subset); each QtQml convenience allowed in documents
(`Component.onCompleted` ordering, attached properties, `Connections`,
`Timer`) is another corner to replicate faithfully.

B′ is not hypothetical — **PureQML/qmlcore**
(github.com/pureqml/qmlcore, MIT) built exactly this shape years ago: a
Python AOT compiler turning a QML dialect into a single plain-JS file
over a small hand-written runtime (bindings, signals, model-view,
minimal controls; DOM/HTML5 plus TV/mobile targets). It proves the
three-part runtime above is a bounded artifact — and simultaneously
embodies the fidelity cost: qmlcore is openly "not 100% compatible and
improved in some aspects" (mandatory semicolons, its own focus model,
its own element set). It could afford to be a dialect because it has
*one* home; for us the same drift is poison, since the whole point is
one document running against the device's real V4 or the browser
interchangeably. Also a maintenance datum: last release 2021 — owning a
QML compiler is a standing cost even for a team that shipped one. If B′
is ever built, qmlcore's compiler front half (parser, dependency-
recording binding evaluation) is the thing to study first.

Verdict: B′ is the credible *eventual* browser-local home — it likely
beats A on payload where load time matters, while A beats it on fidelity
(A ships the real V4; B′ owns every semantic corner) — but it changes
the §4.1 sequencing not at all: like A it builds no sync protocol, gives
nothing to tui-remote, and can't touch the device. Quiet corollary for
today: keeping the Wui document language small, boring, and
compiler-enforceable is what keeps B′ open.

The browser-home flavors, side by side:

| | Ships to the browser | Weight | Fidelity risk |
|---|---|---|---|
| **A** (WASM) | the real V4 engine | multi-MB | zero — same engine |
| **B′** (compile to JS) | compiled JS + small runtime | tens of KB | every semantic corner owned |
| **C** (server home) | dumb patcher | tens of KB | zero — engine never leaves the device |

## 4. Relation to tui-remote.md — same subsystem

WUI-over-WebSocket **is the rung-4 scene seam with a different
vocabulary**. `tui-remote.md` §2.4 already spotted the asymptote (a
renderer-agnostic synced tree where terminal is one backend) and stepped
back to Tui; WUI is what happens when you don't step back. Everything in
its §9 is vocabulary-agnostic and transfers verbatim:

- stable node ids; "the engine's NOTIFY signals ARE the diff";
- `NodeInsert` / `NodeRemove` / `NodeReparent` / `PropertyUpdate` /
  `SignalEmission` frames;
- the three property buckets (§9.2): authored inputs cross server→client;
  layout outputs never cross; interaction state is client-authoritative
  with async notify;
- custom-component flattening (§9.6): the browser client needs only the
  base WUI vocabulary, never the app's `.qml` files.

Two deltas vs the Tui scene seam:

1. **WUI is born remote.** Tui has a local mode and the seam is optional;
   a browser is always another process, so for WUI the seam is
   constitutive. WUI could therefore be the *first* consumer that forces
   the rung-4 sync layer to exist, with the Tui scene seam inheriting it.
2. **No layout engine at all.** Tui needs Yoga; WUI doesn't, because
   Yoga *is* a C++ port of CSS flexbox (§2.2) — the property names
   (`flexDirection`, `justifyContent`, `alignItems`, `flexGrow`) pass
   straight through as CSS and the browser lays out natively. Layout
   never crosses the wire; window resize costs zero traffic.

If the sync layer is built once, vocabulary-neutral, both Tui-remote and
WUI get it — and having two renderers is what keeps the protocol honest.

### 4.1 The home axis — and which home to start with (decided)

Options A and C are the two ends of tui-remote's object-location axis,
transplanted to a browser peer:

- **local QML** = option A: engine and render target in one process
  (wasm-qorejs touching the DOM) — the analogue of `qorejs app.qml` on
  a TTY;
- **remote QML** = option C: document on the device, browser as dumb
  renderer — the analogue of `--serve` / the rung-4 scene seam;
- **a mix** = tui-remote's homed objects: some objects live where the
  data is (device — `Sql`, `Process`, sensors), some where the
  interaction is (browser — `Geolocation`, Canvas, latency-critical
  input). §2.6 bucket 4 is already this, arrow reversed.

One honest asymmetry vs Tui: there, local is primary and remote an
add-on; a browser is always physically another process, so for WUI
remote (C) is the natural default and local (A) is the exotic mode you
buy with a WASM download. The mix reframes homed objects from a bucket-4
afterthought into the general model — **every object has a home; pure-
local and pure-remote are the degenerate cases where all homes
coincide** — and lets one app *migrate* along the axis: start pure C,
then home a canvas-heavy or typing-heavy subtree on the browser when RTT
hurts, without rewriting the document. Consequence: design the sync core
around per-object home from day one, not bolted on.

**Decided: start with the server home (option C).** Three reasons, in
order of weight:

1. **C is the degenerate case that still builds the general machinery.**
   "Everything homed on the server" exercises the whole sync core — ids,
   NOTIFY relay, frames, the §9.1a input races — with exactly one home;
   the mix later means *adding homes* to an existing protocol. A builds
   no protocol at all, so it's a dead end on the path to the mix, while
   C is a prefix of it.
2. **C is where the niche lives.** CM4 dashboards and config UIs need
   the device side regardless; under C that's the whole app, under A
   you'd hand-roll per-app the wire protocol you refused to build.
3. **Toolchain cost.** C is QObjects + a `Qore.*`-pattern WebSocket
   plugin + one JS file; A is a second platform port (emscripten,
   Qt-for-WASM, static linking, payload tuning) before the first pixel.

And tui-remote gets a vote: C forces the vocabulary-neutral rung-4 layer
into existence, which the Tui scene seam inherits; A gives nothing back
to the rest of the roadmap.

## 5. Vocabulary — what a web developer should find

Web history is unambiguous: toolkits that *hid* HTML died (GWT, JSF);
frameworks that won *are* HTML with reactivity on top (React renders real
elements; Vue templates are HTML). So:

### 5.1 Layer 1 — HTML itself, as QML types

One QML type per HTML element: `Div`, `Span`, `P`, `A`, `Img`, `Form`,
`Input`, `Select`, `Ul`/`Li`, `Table`, `H1`…, `Header`, `Footer`,
`Section`, `Nav`, `Canvas`, `Video`. Attributes as properties, DOM events
as signals (`A { href: "/docs"; onClicked: ... }`), children via the
default property (same `data` routing as TuiItem quirk #27, so `Timer` /
`Connections` / Qore bindings nest freely). Boring on purpose. Real
semantic tags → accessibility for free.

A generic `Element { tag: "dialog" }` remains as the escape hatch for
anything unmirrored.

### 5.2 Styling — three tiers

CSS is the one pillar QML has no answer for. Don't invent a theming
abstraction; CSS is the theming abstraction (§2.2).

1. **Typed first-class properties** for the common set: `color`,
   `background`, `padding`, `margin`, the flexbox group — where bindings
   shine: `background: hovered ? "#eee" : "white"`.
2. **`css: {}` map** — full escape hatch.
3. **`classes: [...]`** + `Page.stylesheets` — external stylesheets,
   design systems, Tailwind-style utility CSS. A web dev walks away
   without this tier.

### 5.3 The app-level quartet (the genuinely new elements)

- **`Repeater`** — DOM-aware model/delegate sibling of QtQml's
  `Instantiator`. React's `.map()` as a language feature; table stakes.
- **`Router` / `Route`** — URL ↔ component over the History API (§2.4),
  back-button correctness. No QML precedent; an SPA is not credible
  without it.
- **`Fetch`** (or promise API) — declarative data fetching. Under option
  C it runs server-side via NAM: no CORS, credentials stay server-side —
  arguably better than browser fetch (§2.6 bucket 3).
- **`Viewport`** singleton — `width` / `breakpoint` so media queries
  become ordinary bindings:
  `flexDirection: Viewport.width < 600 ? "column" : "row"`.

Plus **page chrome**: `Page { title; stylesheets; meta }` as root.

### 5.4 Layer 2 — semantic widgets, authored in QML

`Column`, `Row`, fancy `DataTable`, etc. — QML compositions over Layer 1,
exactly the TuiQml experiment's widgets-over-primitives pattern. Not part
of the core; grows by need.

### 5.5 Client-homed capability elements (bucket 4, later)

`Geolocation`, `Clipboard`, `Notification`, `AudioPlayer`, … — non-visual
elements homed on the browser (§2.6), added on demand. Each needs the
browser runtime to implement its client half (including permission
prompts, §2.4).

## 6. Known friction points (eyes open)

1. **Mixed inline content.** HTML's bread and butter —
   `<p>See the <a>docs</a></p>` — is miserable as nested QML objects.
   Answer: a markup-in-string property (Tui `Label.markup` precedent), or
   sanitized `html:`. Prose is data, not tree structure.
2. **Two-way binding / forms.** `Input.value` wants to flow both ways;
   QML bindings are one-way. **Resolved** (§9.1a): onChanged-writes-back
   convention + three sync-core mechanisms (provenance-suppressed relay,
   epoch-tagged server-wins sets, payload-carried event values) — the
   tui-remote §9.4 controlled-input reconciliation, decided.
3. **Animation.** Never run animation timers in QML under option C
   (60 updates/s over the wire). Map to **CSS transitions**:
   `transition: "background 0.2s"` as a property; QML sets endpoint
   values, the browser interpolates natively. LiveView's answer too.
4. **Array-property reactivity.** QML `property var` arrays don't NOTIFY
   on in-place mutation — state updates must reassign
   (`todos = todos.concat(...)`), which is precisely React's immutability
   idiom. Familiar to the target audience, but must be documented, or
   mitigated with a `ListModel`-style element.

## 7. Vocabulary test — TodoMVC sketch

TodoMVC exists in every JS framework precisely for comparison. Where this
file reads naturally the vocabulary is right; where it fights, a gap.

```qml
// todo.qml — TodoMVC against the imagined Wui vocabulary
import Wui

Page {
    id: page
    title: "todos"
    stylesheets: ["todomvc-app.css"]     // tier-3 styling: unmodified upstream CSS

    // --- state: plain QML properties ARE the store ---
    property var todos: []               // [{ id, text, done }]
    property int nextId: 1

    readonly property var visible:
        router.filter === "active"    ? todos.filter(t => !t.done)
      : router.filter === "completed" ? todos.filter(t =>  t.done)
      :                                 todos
    readonly property int remaining: todos.filter(t => !t.done).length

    function add(text) {
        if (!text.trim()) return
        todos = todos.concat({ id: nextId++, text: text.trim(), done: false })
    }
    function toggle(id)      { todos = todos.map(t => t.id === id ? ({...t, done: !t.done}) : t) }
    function remove(id)      { todos = todos.filter(t => t.id !== id) }
    function clearCompleted(){ todos = todos.filter(t => !t.done) }

    Router {
        id: router
        // "#/", "#/active", "#/completed"
        readonly property string filter:
            path === "/active" ? "active" : path === "/completed" ? "completed" : "all"
    }

    Section {
        classes: ["todoapp"]

        Header {
            H1 { text: "todos" }
            Input {
                classes: ["new-todo"]
                placeholder: "What needs to be done?"
                onEnterPressed: { page.add(value); value = "" }   // value: client-authoritative
            }
        }

        Ul {
            classes: ["todo-list"]
            Repeater {
                model: page.visible
                delegate: Li {
                    classes: modelData.done ? ["completed"] : []
                    Input {
                        type: "checkbox"; classes: ["toggle"]
                        checked: modelData.done
                        onChanged: page.toggle(modelData.id)
                    }
                    Label { text: modelData.text }
                    Button { classes: ["destroy"]; onClicked: page.remove(modelData.id) }
                }
            }
        }

        Footer {
            classes: ["footer"]
            visible: page.todos.length > 0

            Span {
                classes: ["todo-count"]
                markup: "[b]" + page.remaining + "[/b] item" + (page.remaining === 1 ? "" : "s") + " left"
            }
            Ul {
                classes: ["filters"]
                Li { A { href: "#/";          text: "All";       classes: router.filter === "all"       ? ["selected"] : [] } }
                Li { A { href: "#/active";    text: "Active";    classes: router.filter === "active"    ? ["selected"] : [] } }
                Li { A { href: "#/completed"; text: "Completed"; classes: router.filter === "completed" ? ["selected"] : [] } }
            }
            Button {
                classes: ["clear-completed"]
                visible: page.remaining < page.todos.length
                text: "Clear completed"
                onClicked: page.clearCompleted()
            }
        }
    }
}
```

First reading of the test:

- **Reads naturally**: state-as-properties, derived state as `readonly
  property` bindings (`visible`, `remaining` — no selectors/memoization),
  `Repeater` over a filtered array, filter links as bound `classes`,
  visibility as a bound `visible`.
- **Fights**: immutability reassignment (§6.4); `Input.value` two-way flow
  and its clear-after-submit (§6.2); the edit-on-double-click TodoMVC
  feature (omitted — needs per-row edit state, a good second test);
  `markup` vs real inline HTML (§6.1).

## 8. Beyond the QML (the option-C stack)

Layered build order:

1. **`Qore.WebSocket`** plugin (QtWebSockets) following the modular
   `Qore.*` pattern — browsers can't speak raw TCP (§2.4). Plus a tiny
   HTTP bootstrap serving `index.html` + the client runtime.
2. **Vocabulary-neutral tree-sync layer** — the rung-4 core from
   `tui-remote.md` §9 (ids, NOTIFY relay, frames). Shared with the future
   Tui scene seam.
3. **`Wui` module** — Layer 1 elements + the quartet. Server-side items
   are near-empty QObjects; `qt_add_qml_module`, pure Core+Qml, zero
   QtQuick, zero qore-core (host-agnostic like `Tui`).
4. **Browser runtime** — one framework-free JS file: WebSocket client,
   frame decoder, type→tagName table, DOM patcher, event encoder,
   client-authoritative input handling.

Wire format: JSON (native to both the browser and V4; quirk #26 precedent).

Sessions: each browser connection = its own document instance → the
per-connection engine/thread question shared with `interactive-hosting.md`
item C's production socket REPL. Same infrastructure when it lands.

## 9. Open questions

| # | Question | Notes |
|---|----------|-------|
| 9.1 | Two-way input idiom | **DECIDED** → §9.1a: onChanged-writes-back convention, no sugar; the real work is three wire mechanisms in the sync core (tui-remote §10.18 twin) |
| 9.2 | Inline content | `markup` (BBCode, Tui precedent) vs sanitized `html:` vs both |
| 9.3 | Array state ergonomics | document the reassignment idiom vs provide a `ListModel`-ish element with granular sync |
| 9.4 | Attribute coverage | full per-element typed attrs vs common core + `attrs: {}` map |
| 9.5 | Event payloads | which DOM event fields cross the wire (target value, key, mouse pos) — each is bandwidth; partially forced by §9.1a: input-owned discrete events carry the current value |
| 9.6 | Sessions | engine per connection? thread pool? shared-state broadcast mode (dashboards)? |
| 9.7 | SSR / first paint | ship initial tree as rendered HTML for instant paint, then hydrate — or accept a blank-until-connected page |
| 9.8 | Client-side JS escape hatch | can a delegate carry a snippet that runs in the browser (LiveView "hooks")? Punting is fine for v1 |
| 9.9 | Security | client can emit any signal on any node id; writes must be whitelisted to declared input-owned props (tui-remote §10.7 twin) |
| 9.10 | Module naming | `Wui` vs `Web` vs `Dom`; element casing (`Ul` vs `UnorderedList`) |
| 9.11 | Canvas / imperative drawing | contents are a draw-call stream, not state (§2.3): ship draw ops (a rung-3 island), run client-side code (9.8), or punt |
| 9.12 | Client-homed capability elements | protocol for browser-homed objects (§5.5): interface, permission flow, disconnect semantics — reversed-home twin of tui-remote §6.3 |

### 9.1a Two-way input idiom (decided)

**The idiom is the boring one: the onChanged-writes-back convention, no
`bind:`-style sugar.**

```qml
Input {
    value: page.draft                       // down: property binding
    onValueChanged: page.draft = value      // up: handler writes back
}
```

Web frameworks collapse this pair into one token (Svelte `bind:value`,
Vue `v-model`) because they own their compilers. We don't own QML's
parser, so "sugar" could only be a helper element or a string-named
magic property — both clunkier than the two lines they replace, and the
string variants lose qmllint. The two-liner is already the native
QtQuick idiom (`text:` + `onTextChanged:`); nothing WUI-specific to
learn. Sugar can be layered later if real apps show the pattern grating;
an idiom can't be retracted. The write-back loop terminates via the
standard equality guard in `Input`'s C++ setter (`if (m_value == v)
return`).

The idiom choice is the cheap half of the question. The genuine design
work is **three wire mechanisms**, all vocabulary-neutral and owned by
the rung-4 sync core (co-owned with tui-remote — this section answers
its §10.18):

1. **Provenance-suppressed relay.** "The NOTIFY signals ARE the diff"
   (tui-remote §9.5) gains its one exception: when the server applies a
   client notify to an input-owned property, the resulting NOTIFY must
   NOT be relayed back to the connection it came from — the echo carries
   a value one RTT stale and clobbers everything typed since (per-
   connection suppression flag around the apply path).
2. **Epoch-tagged deliberate sets, server-wins.** A deliberate server
   write (`input.value = ""` after submit) MUST cross, even into a
   focused input, and must be distinguishable from an echo: it bumps a
   per-property epoch counter; the client discards its own pending state
   for older epochs. The browser patcher never touches a focused input's
   value except on an epoch bump. (The DOM helps: programmatic
   `el.value = x` fires no `input` event — free client-side echo
   suppression — but resets the caret to the end, hence the hard rule:
   **never transform-as-you-type server-side**; formatting-while-typing
   is client-side or nothing.)
3. **Value-carrying payloads on discrete events.** The server's mirror
   of an input-owned property is only eventually consistent (debounced
   notify races the Enter key), so a handler must never read
   `input.value` — the owning discrete events carry the value as a
   signal argument: `onSubmitted: page.add(text)`. This partially
   forces 9.5: for input-owned properties, their discrete events ship
   the current value.

Two residuals, accepted: a client-originated write must be applied
binding-preservingly (an imperative assignment would destroy a
`value: page.draft` binding — the apply path writes the property without
killing bindings, or the docs state the controlled-input rule); and
server bindings over input values (`Button.enabled:
input.value !== ""`) lag by debounce + RTT — inherent mushiness,
mitigated by per-input debounce tuning, not fixable.

Demo of all three races (simulated wire, adjustable RTT):
claude.ai/code/artifact/242e3292-aa4c-4d78-8196-8b0e65194323.

## 10. Key insights

1. **Reuse the language, not QtQuick.** qmlweb died reproducing the widget
   set; Tui already proved the language stands alone on a new render
   target. WUI is the same move, third target.
2. **QML already has 2 of the web's 3 pillars** (components, reactivity)
   as language primitives; WUI must only supply the platform — mirrored
   HTML — and get out of the way. Hide-HTML toolkits die; embrace-HTML
   frameworks win.
3. **The browser platform is four buckets under option C** (§2.6):
   rendering (DOM+CSS — the tree-sync), input (events — the signal
   relay), APIs made irrelevant by having a real server (`fetch`/storage/
   workers vs NAM/`Fs`/`Sql`/Worker), and genuinely client-side
   capabilities (client-homed proxy elements). Only bucket 4 needs new
   protocol design, and it's tui-remote's homed-object model with the
   home on the browser.
4. **WUI-over-WebSocket = tui-remote rung 4, second vocabulary.** Same id
   space, same frames, same NOTIFY-relay, same property buckets. Build the
   sync layer once, vocabulary-neutral.
5. **Yoga ≡ CSS flexbox**, so WUI needs no layout engine at all — Tui
   layout property names pass through as CSS and the browser lays out
   natively. Layout never crosses the wire.
6. **WUI is born remote** (a browser is always another process), so it may
   be the first consumer that forces the rung-4 sync layer into existence,
   with the Tui scene seam inheriting it.
7. **Continuous interaction must be browser-local, animation must be CSS.**
   Round-trips are for discrete semantic actions only — the LiveView
   lesson, and tui-remote §9.4's authority split verbatim.
8. **The immutable-update idiom falls out of QML's NOTIFY semantics** —
   accidentally identical to React's, i.e. familiar to the audience.
9. **Engine location is a per-app home axis, not a framework fork**
   (§3.1/§3.2/§4.1): option A is the same `Wui` module under a WASM host
   (with B′ compile-to-JS as its lighter-weight rival, §3.2),
   pure-local and pure-remote are degenerate cases of per-object homes,
   and C is the prefix of the mix — hence start with C, keep the item
   render side behind a backend seam, design the sync core around
   per-object home from day one.

## 11. Related

- `plans/tui-remote.md` — §2.4 (the asymptote this plan takes seriously),
  §9 (the scene seam WUI reuses), §10.7/10.17 (shared open questions on
  write authority; §10.18 echo reconciliation is decided by §9.1a), §6.3 (whose
  proxy design §9.12 mirrors with reversed home).
- `plans/tui-terminal-abstraction.md` — orthogonal (rendering ladder for
  terminals); WUI shares nothing below the sync layer.
- `plans/interactive-hosting.md` item C — per-connection engine/session
  infrastructure, shared with §9.6.
- TuiQml experiment — the widgets-as-QML-over-primitives precedent for
  Layer 2.
- Prior art: Phoenix LiveView / Blazor Server (option C's architecture),
  qmlweb (option B's cautionary tale), PureQML/qmlcore (B′'s existence
  proof — AOT QML-dialect→JS compiler, §3.2), Qt for WebAssembly +
  Canonical's QML-in-browser effort (option A family), TodoMVC (the
  comparison rig).
