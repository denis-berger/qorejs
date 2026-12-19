# WUI — web apps written in QML

> **Status: rungs 0, 1 and 2 implemented (§11).** Landed: rung 0 (a
> browser on the state seam + cookie login, §11.1), rung 1 in three slices
> (`--serve-web`, the `Wui` plugin, the keyed `Repeater`, TodoMVC, `Router`/
> `Route`, `Viewport`, `html`, resume, broadcast — §11.6–§11.8) and rung 2 in
> three slices: client hooks (§9.8a → §11.9), adopt-and-patch resume
> (§9.13a → §11.10) and server-side first paint + its budget (§9.13b →
> §11.11). Thread-per-connection measured and parked (§9.6a "Measured").
> §9 fully decided: 9.12 DECIDED 2026-12-16 (§9.12a, client-homed
> capability elements — slices 1–3 LANDED: `Clipboard`, `Notification`,
> `SoundEffect`, `PositionSource`, acting-viewer routing, state refused under
> broadcast); 9.11 DECIDED 2026-12-14 (Canvas = a client hook).
> Decided since: 9.15 (§9.15a, Dialog + showModal) and 9.18 (§9.18a,
> per-viewer navigation under broadcast) — both LANDED with the dashboard
> "real app" slices (§11.12); 9.14's remainder (Element.scripts + on-disk
> module web/) LANDED §11.13. Hash routes render
> under SSR too (§11.11 "Hash routes").
> The 2026-07 review pass decided
> most of §9 (see the table — 9.1, 9.4–9.10, 9.13 have dedicated
> decision sections; 9.2/9.3/9.11/9.12 were leaned and deliberately
> parked until real apps force them). Keyed Repeater reconciliation is
> specified (§6.5); the transport layer (§8 step 1) already exists in
> `Qore.HttpServer`. The TodoMVC sketch (§7) is the working vocabulary
> test, V4-probed. Written to be readable by a non-web engineer — §2 is
> a primer on what the browser platform actually is.
>
> **2026-10 refresh (§11).** Much of the substrate this plan assumed
> "later" has since landed for the tui-remote seams: `Session` (per-
> connection engines), the state seam's JSON frame vocabulary + multi-
> client fan-out + per-peer authz, `HttpServer.setWebSocketAuth`, TLS on
> both seams. §11 records what that changes here: where the sync core must
> live (C++, inside the document's engine — `Session` forbids the host from
> walking the tree), the browser-auth gap in the shipped policy, a few
> internal contradictions fixed in place (§5.3 `Fetch`/`Viewport`, the §7
> sketch), and a proposed **rung 0** that puts a browser on the existing
> state seam before any tree-sync is built.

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
`tui-terminal-abstraction` built for Screen (`TuiAnsiTty`/`TuiTerminal`,
landed: local, headless, buffer and stream impls under one `Screen`). A class-design decision,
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

> **2026-10 status:** the Tui scene seam (rung 4) is still unbuilt, and its
> demand has *weakened*: Tui's remote needs were met by the two seams that
> did land — the screen seam (`--serve`/`--remote-ui`, ANSI over a
> WebSocket) and the state seam (`--serve-state`/`--remote-state`, rung 5).
> So WUI is now not merely the *first* consumer of a tree-sync but plausibly
> the *only* one for a long while. Consequence (§11.2): build it WUI-first;
> keep it vocabulary-neutral only where neutrality is free (ids, frame
> shapes, the inbound whitelist), don't pay for a hypothetical Tui client.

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
   shine: `background: selected ? "#eef" : "white"` (bound to *app
   state*). **Hard rule: hover/focus/active pseudo-states are CSS-only**
   (`:hover` via tier 2/3) — never a QML binding. Under option C a
   `hovered` property would cross the wire per mousemove and paint one
   RTT late, violating §6.3/insight 7 (continuous interaction stays
   browser-local); an earlier draft's `background: hovered ? …` example
   was exactly this bug.
2. **`css: {}` map** — full escape hatch.
3. **`classes: [...]`** + `Page.stylesheets` — external stylesheets,
   design systems, Tailwind-style utility CSS. A web dev walks away
   without this tier.

### 5.3 The app-level trio (the genuinely new elements)

- **`Repeater`** — DOM-aware model/delegate sibling of QtQml's
  `Instantiator`. React's `.map()` as a language feature; table stakes.
- **`Router` / `Route`** — URL ↔ component over the History API (§2.4),
  back-button correctness. No QML precedent; an SPA is not credible
  without it.
- ~~**`Fetch`**~~ — **dropped (2026-10).** Data fetching under option C
  runs server-side via NAM (no CORS, credentials stay server-side — §2.6
  bucket 3), but NAM lives in the dlopen'd `Qore.Network` plugin, and §8
  step 3 promises a `Wui` module that is pure Core+Qml. A `Fetch` element
  would break that promise for a convenience the project's design rule
  already answers: "the JS API surface is Qt's API surface" —
  `import Qore.Network` + `NetworkAccessManager {}` (already a declarative
  `QML_NAMED_ELEMENT`) is the fetch story. Revisit only as a Layer-2 QML
  composition in a separate module that may import `Qore.Network`.
- **`Viewport`** singleton — **`breakpoint` only, not `width`.** A bound
  `Viewport.width` crosses the wire on every resize step (the patcher would
  have to relay a continuous event — §9.5a rule 4 forbids exactly that) and
  re-lays out one RTT late, contradicting §4's "window resize costs zero
  traffic". Instead the app declares named breakpoints, the patcher
  evaluates them client-side with `matchMedia`, and only a *crossing*
  relays (a discrete event):
  `flexDirection: Viewport.breakpoint === Viewport.Narrow ? "column" : "row"`.
  Pure-styling responsiveness stays in tier-2/3 CSS `@media` rules and
  costs nothing; `Viewport` is for when the *tree* must differ (drop a
  sidebar), not when the style must. *(Built as an instance with app-named
  breakpoints, not this singleton-with-enums — §11.8.)*

So the quartet is a **trio**: `Repeater`, `Router`/`Route`, `Viewport`.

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
   mitigated with a `ListModel`-style element. **V4 dialect caveat
   (probed 6.8.2): object spread `{...t, done: !t.done}` is a
   `SyntaxError`** — the React idiom must be written
   `Object.assign({}, t, {done: !t.done})`. Array spread `[...a, x]`,
   arrows, template literals, `?.`, `??` all work. The Wui docs must
   state the supported dialect; this is also B′'s compiler-enforced
   subset (§3.2).
5. **Repeater delegate identity — a design requirement, not ergonomics.**
   The reassignment idiom means every state change hands `Repeater` a
   *fresh array*. A naive Repeater re-instantiates all delegates: a
   NodeRemove/NodeInsert flood over the wire for one toggled checkbox,
   and — worse — the browser DOM nodes are destroyed, losing focus,
   caret, scroll position, and any running CSS transition on the rows.
   React solves this with keyed diffing (`key=`); Repeater needs the
   same: a `keyField` (e.g. `"id"`) so re-evaluation reconciles by key —
   moved rows reparent, changed rows get PropertyUpdates, only true
   insertions/removals touch the node set. Without this, the omitted
   edit-in-place TodoMVC feature (§7) is impossible (the row being
   edited would be destroyed by any other row's update). Supersedes the
   old framing of §9.3 as mere array ergonomics.

   Note on today's baseline: `TuiRepeater` (`lib/tui/tui-repeater.*`) is
   *below* naive — `model` is an `int` count and any change runs a full
   `regenerate()`. Tolerable locally (the cell-buffer diff hides the
   flicker; cost is CPU + focus loss), fatal over a wire. Wui's is a new
   class under the same QML name (`QML_NAMED_ELEMENT(Repeater)` per
   import world, like `Label`/`Button`); a keyed reconciler could later
   backport to Tui.

   Decision list (leans marked; §6.5.7 is the one co-owned with the
   sync core / tui-remote §9):

   1. **Model surface** — `var` array + int count v1; no `ListModel`-ish
      element until an app hurts (decides §9.3's residual).
   2. **Key spec** — `keyField: "id"` string only; a `keyOf` function
      variant is deferred (qmllint-friendly, covers 95%).
   3. **No keyField** — index-keying fallback (React default: right for
      append/truncate, silently wrong on reorder/mid-insert); document
      the trap, no runtime detection (unreliable).
   4. **Duplicate keys** — `qWarning` once + last-wins (React behavior;
      non-fatal on an unattended dashboard).
   5. **`modelData` update** — whole-var reassign on surviving
      delegates; row bindings re-run but target-setter equality guards
      keep the wire quiet. Granular per-field NOTIFY only if measured.
   6. **Reorder algorithm** — v1: simple walk of the new order, move
      mismatches (correct, O(n), moves non-minimal); LIS minimal-move
      (Vue's) later if traffic shows.
   7. **Reorder frame — no new frame needed.** tui-remote §9.5's
      `NodeReparent { id; new_parent_id; index }` already covers it:
      same-parent + new index = in-parent move (client applies
      sequentially; index maps to `insertBefore(node,
      children[index])`). Decision is just to bless that reading in
      the shared frame list — vocabulary-neutral, Tui scene seam
      inherits it.
   8. **`index` in delegates** — expose it; reorder then costs one
      PropertyUpdate per moved row (zebra striping etc.) — accepted.
   9. **Reconciler home** — private to WuiRepeater but written as a
      pure function (old keys + new array → keep/create/destroy/move
      lists) so a TuiRepeater backport is an extraction, not a rewrite.

   Acceptance test: edit-in-place TodoMVC row — typing in one row must
   survive another row's toggle/remove/reorder.

## 7. Vocabulary test — TodoMVC sketch

TodoMVC exists in every JS framework precisely for comparison. Where this
file reads naturally the vocabulary is right; where it fights, a gap.
(Built since as `examples/wui/todo.qml`, edit-in-place included — §11.7
lists where the real file departs from this sketch.)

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

    readonly property var shown:         // NOT `visible` — that's a band-1 prop every element (Page too) inherits
        router.filter === "active"    ? todos.filter(t => !t.done)
      : router.filter === "completed" ? todos.filter(t =>  t.done)
      :                                 todos
    readonly property int remaining: todos.filter(t => !t.done).length

    function add(text) {
        if (!text.trim()) return
        todos = todos.concat({ id: nextId++, text: text.trim(), done: false })
    }
    function toggle(id)      { todos = todos.map(t => t.id === id ? Object.assign({}, t, {done: !t.done}) : t) }  // no object spread in V4 (§6.4)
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
                // read the PAYLOAD, never `value` (server mirror is eventually
                // consistent — §9.1a rule 3); `value = ""` is a deliberate,
                // epoch-bumped server write (§9.1a rule 2)
                onEnterPressed: (text) => { page.add(text); value = "" }
            }
        }

        Ul {
            classes: ["todo-list"]
            Repeater {
                model: page.shown
                keyField: "id"                // §6.5 — without it, a toggle re-keys by index
                delegate: Li {
                    classes: modelData.done ? ["completed"] : []
                    Input {
                        type: Input.Checkbox; classes: ["toggle"]   // enum, not string (§9.4a)
                        checked: modelData.done
                        onChanged: (checked) => page.toggle(modelData.id)   // payload carries the value (§9.5a)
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
  property` bindings (`shown`, `remaining` — no selectors/memoization),
  `Repeater` over a filtered array, filter links as bound `classes`,
  visibility as a bound `visible`.
- **Fights**: immutability reassignment (§6.4) — and V4 has no object
  spread (probed 6.8.2, §6.4), so the update helper is `Object.assign`,
  one notch uglier than the React original; `Input.value` two-way flow
  and its clear-after-submit (§6.2); the edit-on-double-click TodoMVC
  feature (omitted — needs per-row edit state AND keyed delegate identity
  §6.5, a good second test); `markup` vs real inline HTML (§6.1).
- **Fixed in the 2026-10 refresh — the sketch broke its own decided
  rules**, which is the strongest argument for running every rule past a
  sketch: (a) `readonly property var visible` on `Page` collided with the
  band-1 `visible` every element inherits (§9.4a) — renamed `shown`;
  (b) the `Repeater` had no `keyField`, so the §6.5 acceptance test could
  not pass on the sketch itself; (c) `onEnterPressed` read `value` — the
  server's eventually-consistent mirror — which §9.1a rule 3 forbids; it
  now takes the payload. Remaining known gap: `markup:` in the footer
  still uses Tui BBCode while §9.2 leans to sanitized `html:` — left until
  9.2 is decided, since TodoMVC's `<strong>N</strong> items left` is
  precisely the inline-content case that decides it.
- **Probed against real V4 (6.8.2)**: the sketch's JS bodies were run
  through `qorejs -e`. Arrows, `filter`/`map`/`concat`, template
  literals, `?.`, `??`, array spread: all fine. Object spread: rejected
  (fixed above). Moral: every vocabulary sketch gets a V4 probe before
  the vocabulary hardens.

## 8. Beyond the QML (the option-C stack)

Layered build order:

1. **~~`Qore.WebSocket`~~ — ALREADY LANDED (2026-07) as part of
   `Qore.HttpServer`.** The plugin now ships `ws(path, handler)` server
   endpoints (QWebSocket upgrade), the outbound `WebSocket` client,
   `serveStatic(dir)` for `index.html` + the client runtime, and
   `listenTls` for wss. Step 1 is therefore "use `Qore.HttpServer`",
   zero new toolchain — which strengthens §4.1's cost argument for C
   further.
> **Steps 2–4 slice 1 LANDED (2026-10-02) — see §11.6.**

2. **Vocabulary-neutral tree-sync layer** — the rung-4 core from
   `tui-remote.md` §9 (ids, NOTIFY relay, frames). Shared with the future
   Tui scene seam. **Placement now decided: C++ inside the document's
   engine, owned by `Page`, talking through a duck-typed channel** (§11.2).
3. **`Wui` module** — Layer 1 elements + the quartet. Server-side items
   are near-empty QObjects; `qt_add_qml_module`, pure Core+Qml, zero
   QtQuick, zero qore-core (host-agnostic like `Tui`).
4. **Browser runtime** — one framework-free JS file: WebSocket client,
   frame decoder, type→tagName table, DOM patcher, event encoder,
   client-authoritative input handling. Its transport/auth/reconnect half
   is built and tested first as the rung-0 state-seam client (§11.1).

Wire format: JSON (native to both the browser and V4; quirk #26 precedent).
**Confirmed in practice (2026-10):** the state seam ships exactly this —
`{t:"iface"|"dump"|"prop"|"sig"|"ret"|"error"|"log"}` down,
`{t:"hello"|"call"|"set"|"logfilter"}` up, every frame already carrying an
object `id` (`app/qorejs/serve-state-host.js` header). The tree frames are
that vocabulary plus three structural kinds (`ins`/`rm`/`mv`), not the
protobuf names of tui-remote §9.5 — see §11.2.

Sessions: **landed** — the `Session` global (per-connection `QQmlEngine`
over the one process tracker, live-engine cap, invalid-not-throw refusal)
already serves `--serve` and the socket REPL. It also imposes the rule that
places the sync core (§11.2): no `QJSValue` and no host pointer crosses into
a session's object graph.

## 9. Open questions

| # | Question | Notes |
|---|----------|-------|
| 9.1 | Two-way input idiom | **DECIDED** → §9.1a: onChanged-writes-back convention, no sugar; the real work is three wire mechanisms in the sync core (tui-remote §10.18 twin) |
| 9.2 | Inline content | **DECIDED** (§11.8): sanitized `html` — a band-1 property, an allow-list tokenizer in the patcher that builds nodes with `createElement` (never `innerHTML`), plus `escapeHtml()` for data. No `markup`: the target audience writes HTML natively, and BBCode fights insight 2 |
| 9.3 | Array state ergonomics | **superseded by §6.5**: keyed Repeater reconciliation (`keyField`) is required regardless; the residual question is only whether a `ListModel`-ish element is *also* offered for granular sync |
| 9.4 | Attribute coverage | **DECIDED** → §9.4a: three bands — global attrs typed once, per-element typed set (interactive attrs mandatory), `attrs: {}` map for the tail; enums for enum-valued attrs; codegen table decided before element #3 |
| 9.5 | Event payloads | **DECIDED** → §9.5a: subscription-driven listeners, minimal typed payloads from the §9.4a codegen table, typed positional signal params, continuous events client-local, handler-implies-preventDefault |
| 9.6 | Sessions | **DECIDED** → §9.6a: two instance modes (per-connection default + broadcast), v1 all-on-main-thread over one shared `EventTracker` (`installRuntimeOn`, quirk #22); thread-per-connection deferred, shared with interactive-hosting C |
| 9.7 | SSR / first paint | **DECIDED** → §9.13a: v1 blank-until-connected; SSR-hydrate **LANDED §9.13b/§11.11**, sharing the adopt-and-patch path |
| 9.8 | Client-side JS escape hatch | **DECIDED** → §9.8a: named hooks shipped statically (LiveView model), code-over-wire rejected — **LANDED §11.9** |
| 9.9 | Security | Two halves, both **DECIDED**. *Authentication* (who may connect) → §9.9a. *Authorization* (what a connected client may do) → §9.9b: seven-rule inbound whitelist at one sync-core choke point — mandatory, not hygiene: the per-connection engine sits next to `Fs`/`Sql`/`Process`, so a signal emission runs privileged handlers |
| 9.10 | Module naming | **DECIDED** → §9.10a: `Wui`; tag-verbatim element capitalization (`Ul`, `Textarea`); DOM-property attribute names (`tabIndex`); Qt past-tense signals (`onClicked`) |
| 9.11 | Canvas / imperative drawing | **DECIDED (2026-12-14): a client hook.** Contents are a draw-call stream, not state (§2.3); the three options were ship draw ops (a rung-3 island), run client-side code (9.8), or punt. A hook (§9.8a, LANDED §11.9) owns the `<canvas>` — its own drawing or a JS chart library — and the data it draws is element state (`attrs: {"data-points": …}`, read in `mounted()`/`updated()`), so a reconnect or a second viewer redraws with no replay; transient one-shots go through `Element.push()` → `received()`. Proven by `examples/wui/dashboard.qml` (the overview chart, `web/dashboard.js`) and `examples/wui/hooks.qml`. **No draw-op protocol** unless a real app needs drawing driven op by op from the device — and even then a hook interpreting a pushed op list is the first thing to try |
| 9.12 | Client-homed capability elements | **DECIDED (2026-12-16) → §9.12a**: a framework QML component on a WuiElement node with a fixed hook — no new frame, no new C++ (one new optional hook callback, `resumed()`); Qt names where Qt has a counterpart (`PositionSource`); one `permission`/`reason` shape, prompt on first use, gesture-gated actions bound to the parent's click in the browser; disconnected/hidden → `available = false` with the last value kept, actions reject, no replay; broadcast: actions to the acting peer inside a handler else to all, state elements refused. **Slice 1 LANDED 2026-12-16** (mechanism + `Clipboard`, §9.12a); **slice 2 LANDED 2026-12-16** (`Notification`, `SoundEffect`, acting-viewer routing, dashboard alarms); **slice 3 LANDED 2026-12-17** (`PositionSource`, broadcast refusal of state, field log) — §9.12a complete |
| 9.13 | Reconnect / session lifetime | **DECIDED** → §9.13a: grace timeout + full re-dump + client-side form recovery; adopt-and-patch **LANDED §11.10**, SSR-hydrate (its second caller) **LANDED §11.11** |
| 9.14 | Module-provided assets | **LANDED (2026-10-03)**, found by `CliWeb`. Two halves. (1) **`Element.styles`** — any element names the stylesheets it needs; the patcher merges every live element's `styles` into `<head>` (first use first, deduplicated) BEFORE `Page.stylesheets`, so app rules win on equal specificity, and drops a sheet with its last element. `<link>`s are reconciled by href (an unchanged sheet is never re-added — that would flash the page unstyled; resume keeps them). (2) **`/_qore/mod/<URI path>/`** — `--serve-web` mounts the `web/` folder of every module the startup compile loaded (`qt_add_qml_module(... RESOURCES web/x.css)` → qrc `:/qt/qml/<URI>/web/`); only that folder, never the module's QML. `CliView` declares `styles: ["_qore/mod/CliWeb/cli.css"]` (scoped under `.cliweb`, themed by `--cliweb-*` custom properties). The remainder LANDED 2026-10-05 (§11.13): `Element.scripts` (the hooks twin — each src loads once when first named, never removed), and on-disk module folders (the host walks the engine's import paths via the `importPaths()` global, not just qrc — build tree, installed reldir, `QML_IMPORT_PATH`) |
| 9.15 | Confirm / dialog | **DECIDED → §9.15a** (2026-10-05, forced by the dashboard's kill confirm): `Dialog` element + `Element.showModal()`/`close()` built-ins. Inline per-row confirm on a keyed `Repeater` delegate remains the default; a modal is for a destructive action that must block |
| 9.16 | Event vs pending write-back order | **DECIDED** (cli-wui slice 3, a fixed patcher defect): before relaying ANY event or hook emit, the patcher flushes EVERY node's pending (debounced) write-back, not just the event target's. A Save button clicked within the debounce window after typing in a field used to reach the document before the typed value. Regression: `wui-dom-check.js dom` (save button) |
| 9.17 | Defaults never reach the DOM | **DECIDED (2026-10-04)**, found by `CliWeb`: a prop at its schema default is not sent (absent = default), so `Option { value: "" }` carried NO value attribute — and an `<option>` without one submits its TEXT. Making the attribute always present would break the opposite idiom (`Option { text: "x" }` submits "x"), so the fix is the prop TYPE: a `var` prop's only default is unset. `""` and `0` are sent, and on an `attr` route `""` is kept as `value=""` (patcher `setAttr`, SSR `Attrs`); null/undefined remove it. `Option.value` is now `var`; `tabIndex`/`maxLength` already were (so `tabIndex: 0` now reaches the DOM — it was dropped as a default). Rule for new attrs: one whose absence means something different from `""`/`0` is typed `var`. `Img.alt` stays `string` (an author who never set it should not declare the image decorative). Regression: `wui-dom-check.js dom`/`ssr` (`opt-*`, `tab0`) |
| 9.18 | Per-viewer state under broadcast | **DECIDED → §9.18a** (2026-10-05, forced by the dashboard under `--broadcast`): `Router { perViewer: true }` — each viewer keeps its own location; the registry holds the UNION of active routes and each peer's frame stream is a PROJECTION of it. `Viewport` stays shared (style per window with CSS @media) |
| 9.19 | Vocabulary completion | **LANDED (2026-12-19) → §9.19a**: SVG via a parent-inherited namespace in the patcher (+ typed `Svg`/`Path`/`Circle`/…), stateful `Details`/`Progress`/`Meter`/`Fieldset`/`Optgroup`/`Datalist`, ~18 plain tags by codegen; media out |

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

### 9.4a Attribute coverage (decided: three bands + enums + codegen table)

HTML's attribute surface is hundreds of names, plus two open-ended
families (`data-*`, `aria-*`) that are untypeable by construction — so
an `attrs: {}` escape hatch must exist regardless; the question is only
how much typed coverage rides on top. Three bands:

1. **Global attributes, typed once** on the base `WuiElement` every
   element inherits: `classes`, `title`, `tabIndex` (§9.10a casing),
   `visible`, `text`, `hook` (§9.8a reservation), plus the §5.2 styling
   tiers. Two need a stated semantic (2026-10, the §7 sketch used both
   without one):
   - **`visible`, not `hidden`** — QML muscle memory, and §9.9b rule 3
     already reasons in `visible`. The patcher implements `visible: false`
     as inline `style.display = "none"`, NOT the `hidden` attribute: the
     UA rule behind `[hidden]` is an ordinary `display: none` that any
     author rule like `.footer { display: flex }` silently overrides — the
     classic web bug, and tier-3 stylesheets (TodoMVC's own CSS) are
     exactly where it bites. The subtree stays in the DOM (`v-show`, not
     `v-if`); a `Loader`-ish element is the answer when it must not exist.
   - **`text`** = one leading text node the patcher owns, NOT
     `el.textContent` (which would wipe element children). So `text` and
     children coexist — `text` renders first — and updating `text` touches
     only that node. Text *between* children is mixed inline content,
     §6.1's problem, not `text`'s.
2. **Per-element typed set.** Part of it is *mandatory*, not
   ergonomics: the DOM distinguishes attributes from properties —
   `setAttribute("value", …)` sets the initial value; the live value is
   the `el.value` DOM *property*, likewise `checked`/`selected`/
   `disabled`/`open`. The patcher must know which route to take, and
   for `value`/`checked` also the §9.1a input-owned rules (epochs,
   never touch focused) — knowledge that only exists for typed
   properties. So interactive attributes MUST be typed. On top: the
   high-frequency conveniences (`href`, `src`, `alt`, `placeholder`,
   `type`, `name`, `for`, `min`/`max`/`step`) — qmllint, autocomplete,
   typed PropertyUpdate frames. ~5–15 per element.
3. **`attrs: {}` for the tail** + `data-*`/`aria-*`. Patcher semantics:
   `setAttribute`/`removeAttribute`. Reactivity: `var` map, whole-map
   reassign (§6.4 idiom); the patcher diffs old-vs-new map client-side
   and touches only changed attributes — no server-side granular
   machinery.

**Enum-valued attributes are QML enums, not strings** (decided):
`type: Input.Checkbox`, `method: Form.Post`, not `"checkbox"`.
Rationale: typo safety at qmllint/completion level, and consistency
with the Qt surface everywhere else in qorejs. Consequences owned:
each enum-valued attr carries a `Q_ENUM` mirror of its HTML value set
(maintained in the codegen table below, so drift is a table edit); the
serializer maps enum → the HTML string on the wire (the patcher only
ever sees DOM strings); declarative `QML_NAMED_ELEMENT` types surface
their `Q_ENUM`s fine (quirk #1 family — subclass/own enums, no
`newQObject` singleton trap #21). An `attrs: {}` entry stays a raw
string — the map is the untyped door by design.

**Codegen table, decided before element #3 is written by hand.**
Element classes are near-empty property bags — mechanical shape. One
table (element → attr, type, attribute-vs-property route, input-owned
flag, enum value set) generates the C++ element classes (or feeds one
generic class + metadata) AND the browser patcher's type→behavior
table — one source of truth, two artifacts. Retrofitting codegen over
40 hand-written classes is churn; over 2, free.

### 9.5a Event payloads (decided)

Which DOM events become `SignalEmission` frames, carrying which fields.
The raw DOM event object never crosses (MouseEvent alone is ~25 fields,
mostly meaningless server-side). Five rules:

1. **Subscription-driven listeners.** The server knows which signals
   have QML handlers; `NodeInsert` metadata tells the patcher which DOM
   listeners to add per node. No handler = no listener = zero traffic —
   `mousemove` over a `Div` costs nothing unless `onMouseMove` is
   declared.
2. **Minimal typed payload per event type**, owned by the §9.4a codegen
   table (new column: element → events → payload fields), feeding both
   the C++ signal signatures and the patcher's event encoder:
   `clicked(button, modifiers)`; `keyPressed(key, modifiers)` (string
   key `"Enter"`/`"a"`, modifier flags — Tui `Mod.*` precedent);
   input-owned discrete events (`changed`/`submitted`/`enterPressed`)
   **carry the current value** (forced by §9.1a rule 3 — a handler must
   never read the server's eventually-consistent mirror);
   `focused`/`blurred` carry nothing; mouse coordinates only where they
   mean something (`Canvas`), element-relative.
3. **Typed positional signal parameters, not an event object.**
   `onKeyPressed: (key, mods) => …` — quirk-#3-verified, qmllint-checked.
   A `var` event-object arg would lose typing and invite expecting the
   full DOM surface.
4. **Continuous events are client-local** (§6.3's rule applied to
   events): `scroll`, `mousemove`, per-keystroke `input` are never
   relayed as events — input text reaches the server only as the
   debounced input-owned property notify (§9.1a); scroll position is
   client-authoritative interaction state (tui-remote §9.2 bucket).
   Genuine subscriptions (`onMouseMove` for drag) relay throttled
   (~50 ms) with a docs warning.
5. **Handler-implies-preventDefault.** The browser decides default
   actions (form submit navigates, `A` click navigates)
   *synchronously*; the server is an RTT away, so the decision is
   static and client-side: subscribing a handler makes the patcher
   `preventDefault()` before relaying — `Form { onSubmitted: … }` must
   not navigate away and kill the session; `A { href: … }` with no
   handler keeps native navigation (Router catches it). Escape hatch
   for handler-AND-default: a band-2 bool prop (`defaultAction: true`).
   LiveView's answer too (`phx-submit` implies prevent).

Security (ties to 9.9's whitelist): payload fields are client-supplied —
the server decoder validates types against the same table, drops unknown
fields, and rejects a value payload aimed at a non-input-owned property.

### 9.6a Sessions and threading (decided)

Two independent axes.

**Instance model (per-app choice, both modes v1):**

- **Per-connection engine** (default; the LiveView model): each
  connection gets its own document instance and state — two operators
  on different forms don't collide. Few MB per engine; cap + reject
  beyond N (1 GB CM3+ bound). The cap counts *live engines*, not live
  sockets — a disconnected engine holds its slot through the §9.13a
  grace timeout.
- **Broadcast** (dashboard mode): ONE document; the sync layer fans
  frames out to N connections; any viewer's click runs on the shared
  document. §9.1a's provenance suppression already does the right
  multi-viewer thing: the originating connection is not echoed, all
  *other* viewers see the update. Nearly free once per-connection
  works.

  **2026-10: the state seam already built and debugged this shape** (its
  multi-client, tui-remote §10.5a). Lessons to inherit, not rediscover:
  NOTIFY/signal connections are hoisted to *document* lifetime and fanned
  out to a peer list — per-peer connections fire each NOTIFY N times and
  leak one connection per peer ever seen; provenance is a per-apply
  `writer` naming the originating peer; a send failure and `closed` funnel
  into one idempotent `dropPeer` (a socket wrapper can die without
  `closed`); the server object must be GC-safe (the `GcPin` wedge — a
  collected `HttpServer` killed every socket without `closed`). And a
  test rule: a broadcast test may only assert *peer-local* invariants —
  two peers mutating shared state legitimately interleave (the
  `test-rung5-multiclient` false flake).

**Threading (v1: everything on the main thread):**

> **The session infrastructure LANDED elsewhere first** (2026-07-27): the
> per-connection engine is the JS `Session` primitive built for
> `plans/tui-terminal-abstraction.md` §7.3 and used by `--serve` and the socket
> REPL. Wui inherits it — including the main-thread choice, the live-engine cap,
> and the "no `QJSValue` across engines" rule.

All engines on the main thread sharing ONE `EventTracker` — exactly
the quirk-#22 multi-engine shape `installRuntimeOn(engine, tracker)`
was built for (`examples/embed/shared-tracker.cpp`). QHttpServer +
QWebSocket live there too: zero cross-thread marshaling.

The hazard, documented not engineered-around: one session's
*synchronous* work stalls all sessions. `Process`/NAM are async (fine);
**`Sql` queries are synchronous** — a 2 s query in session A freezes
session B. v1 answer: docs + push heavy queries to a `Worker` (the
medicine any Qt GUI app takes). Thread-per-connection (engine
constructed inside its thread, quirk #24; frames cross to the socket
as queued JSON, quirk #26 precedent) is deferred until a real app's
handlers measurably stall the loop — and should then be built ONCE as
the session infrastructure shared with `done/interactive-hosting.md` item
C's production socket REPL (same per-connection engine/thread
question; whichever lands first owns it).

**Measured (2026-10-04, `tests/tui/wui-stall-probe.sh`; pinned by
`test-wui-rung1.sh` §12).** Two kinds of slowness, and only one is a
problem. Host: Ryzen Threadripper PRO 3945WX — re-run on a CM3+/CM4S, where
expect roughly 10× every time below.

| Case | Tab A | Tab B's ping RTT |
|---|---|---|
| idle | — | 0.1 ms median, 0.2 ms p95 |
| spin 100 ms / 500 ms | 100 / 500 ms | 80 / 480 ms (from 20 ms in) |
| SQLite insert 100k rows | 83 ms | 63 ms |
| SQLite unindexed `LIKE` + `GROUP BY`, 100k rows | 16 ms | not stalled (B came 20 ms later) |
| JSON round trip, 100k objects | 376 ms | 379 ms |

- **Blocking: real, and exactly as long as the handler.** Every other tab
  waits out all of it; there is no slicing.
- **Load: not a problem.** One ping costs the server ~45–150 µs of CPU, so the
  one thread's ceiling is about 7–20k events/s here (~1–2k/s on a board, an
  extrapolation). 64 tabs at 50 events/s each (3.2k/s, far beyond human rates
  and near the §9.9b per-connection limit of 100/s) used 14% of one core,
  0.2–1.6 ms median RTT.

**Verdict: stay parked.** Thread-per-connection would buy isolation from
blocking handlers, not throughput, and the cure for blocking is still a
`Worker` (or an async API) in the handler that blocks. Revisit when a real
app's handler shows up in the first table: a sync query on a large unindexed
table, or a big parse.

Lifecycle: the server process must not idle-exit — the listening
server object retains the tracker (quirk #31's long-lived-actor
reasoning). Already the case: `JsHttpServer` retains the auto-quit
tracker while listening (`lib/qt-bindings/httpserver/js-http-server.h`),
so a WUI server built on it inherits the behavior.

### 9.8a Client-side JS hooks (decided: named hooks, post-v1, shape reserved now)

Some jobs are constitutionally browser-side and no tree-sync expresses
them: imperative DOM calls ("focus this input", "scroll log to
bottom", "select the inserted text"), handing a node to a third-party
JS library (charts, maps, rich-text editors), Canvas drawing (§9.11),
micro-interactions too latency-sensitive for the wire. Every
server-rendered framework hits this wall; LiveView's hooks are the
proven answer.

**The fork — where does the client code come from:**

- **Named hooks, shipped statically (CHOSEN).** Element carries a name
  reference (`hook: "chart"`); the app author writes a `hooks.js`
  served via `serveStatic` beside the patcher, registering objects
  keyed by name. The patcher calls `mounted(el, ctx)` on NodeInsert of
  a hooked node, `updated()` after applying PropertyUpdates,
  `destroyed()` on NodeRemove. LiveView's `phx-hook` verbatim.
  CSP-clean (no eval).
- **Code over the wire (REJECTED).** A JS string in the tree that the
  client `eval()`s: breaks CSP; the snippet runs in the *browser's*
  dialect while the document runs V4 — the §3.2 two-dialect poison
  inside a single app; server-supplied executable strings are a
  security smell. Inline-snippet-at-NodeInsert is the same minus
  dynamism.

**Post-v1, but the shape costs one reservation now:** a `hook` string
property in `WuiElement`'s band-1 set (§9.4a), and the patcher's
node-lifecycle points are where the three callbacks slot in later. No
machinery today.

**Contract sketch (when it lands):** `mounted(el, ctx)` / `updated()` /
`destroyed()`; `ctx.emit(name, payload)` becomes a SignalEmission on
the hook's own node, validated server-side like any §9.5a event; **no
direct property writes from hooks** — inbound data flows only through
declared signals, keeping 9.9's whitelist story intact.

**Tie-ins:** §9.11 Canvas — "hand the `<canvas>` to a chart library
via a hook" likely IS the v1 answer, beating a draw-op wire protocol;
§9.12 client-homed elements — a `Geolocation {}` proxy is structurally
a *framework-authored* hook (client module, lifecycle-bound to a node,
emitting state inward), so the patcher can run both through one
behavior-module mechanism keyed by type name or hook name.

### 9.9a Authentication (decided: framework ships the seam, app ships the policy)

Threat model: every client frame is a signal emission or property write
into a live engine next to `Fs`/`Sql`/`Process` — whoever reaches the
port drives privileged handlers. Authentication (who may connect) is a
separate layer from 9.9's whitelist (what a connected client may do);
the whitelist is defense-in-depth after auth, not a substitute.

Layers, bottom up:

1. **Network posture** (deployment, docs only): bind the LAN interface,
   not `0.0.0.0`; firewall. Hygiene, not auth — any LAN device still
   connects.
2. **Transport**: `listenTls` exists, so wss works today. Embedded
   wrinkle: no public CA issues certs for `192.168.x.x` — options are
   self-signed + click-through, a device-generated CA installed once on
   operator machines, or plain HTTP on a physically trusted LAN.
   Deployment decision; docs push wss wherever the UI carries secrets.
   TLS is privacy, not identity.
3. **Authentication tiers** (app picks one):
   - **none** — legitimate for kiosk/trusted-LAN, but must be an
     explicit choice, never a silent default;
   - **shared secret** — bootstrap page presents login (or HTTP
     Basic); success sets a session **cookie**; the WebSocket upgrade
     is verified against it. One secret per device — fits a config UI;
   - **per-user accounts** — app territory; the framework ships no
     user database.

Mechanics that must be right:

- **Cookie at upgrade, not headers or query.** Browsers cannot set
  custom headers on a WebSocket handshake; a query-param token leaks
  into logs; a first-message auth frame leaves the socket open
  pre-auth. The cookie (set by the same-origin bootstrap page) arrives
  in the upgrade request, and `Qore.HttpServer`'s
  `addWebSocketUpgradeVerifier` is exactly the seam — refuse before any
  engine/session exists.
- **Origin check, mandatory.** Cross-site WebSocket hijacking: any page
  in the operator's browser can open a WebSocket to the device and the
  browser attaches the session cookie. The upgrade verifier must match
  the `Origin` header against the device's own origin. Cheap; the
  classic mistake to skip.
- **Resume token ≠ credential.** §9.13a's session token proves
  *continuity* (which engine to reattach), never identity — otherwise a
  leaked reconnect token is a login. Resume requires BOTH the valid
  auth cookie AND the matching session token.

Framework deliverable (small): an optional `authenticate(request)`
callback on the WUI server object, wired into the upgrade verifier
(default policy: Origin must match, else reject), plus a helper for the
login-page/cookie dance. Everything else already exists (`listenTls`,
upgrade verifier, `serveStatic` for the login page).

**2026-10-02: gaps 1 and 2 below are CLOSED for the state seam — see §11.1
slice 2** (login route + cookie policy in `installAuth` +
`JsWebSocket.requestHeaders()`). Gap 3 held: the principal plumbing was reused
unchanged. The WUI `--serve-web` host reuses all of it.

**2026-10: the seam landed, the browser policy did not.**
`HttpServer.setWebSocketAuth(fn)` IS the `authenticate(request)` above —
evaluated inside the upgrade verifier, request headers visible, fail-closed
on throw, refusal before any socket/engine/`Session`. But the shipped
policy (`installAuth` in `app/qorejs/remote-shared.js`) checks an
`Authorization: Bearer` header, which **a browser cannot send** on a
WebSocket handshake (the very constraint this section opens with). Its
comment claiming token-only config is "usable from a browser" is wrong for
the same reason. So WUI still owes:

1. **A cookie policy through the same hook** — parse `Cookie`, verify a
   session cookie issued by the login route (HMAC-signed, `HttpOnly`,
   `SameSite=Strict`, `Secure` under TLS), Origin mandatory (not optional
   as in `installAuth`, where a qorejs peer legitimately sends none — a
   browser always does).
2. **Upgrade identity → socket correlation.** The state/screen seams
   sidestep this with an in-band `hello` frame carrying the token
   (bounded pre-auth by `QOREJS_MAX_PENDING` + a 5 s timeout — a
   pragmatic answer to this section's "first-message auth leaves the
   socket open" objection). A browser has no token to put in `hello`
   without exposing it to page JS. The cookie therefore has to reach the
   connection: the server-side socket wrapper (`JsWebSocket` in
   `js-http-server.cpp`) exposes only `send` today — it needs the upgrade
   request (`QWebSocket::request()` headers, or the verdict object
   returned by the auth hook, attached to the socket) so the host can
   resolve the principal and hand it to `Session.load(url, {principal})`
   — the screen seam's per-principal document path, reused unchanged.
3. **Principal plumbing is reused, not redesigned**: `lookupPrincipal`
   (null-prototype table — the `constructor`-token bypass already fixed
   once), roles, `QOREJS_REMOTE_ACL` with per-principal `doc`, and the
   log-grant clamp all come from `plans/remote-authz.md` as-is.

### 9.9b Authorization — the inbound whitelist (decided)

After §9.9a auth, a connection may send exactly two frame kinds:
`SignalEmission{node_id, signal, payload}` and input-owned property
notifies (§9.1a). A malicious or buggy client can forge any node id,
signal name, property name, or payload — every inbound frame is
treated as hostile; the patcher's good behavior is convention, not a
control.

**Key insight: the whitelist already exists — it is §9.5a's
subscription set.** The server already computes which signals have
handlers per node (to tell the patcher which DOM listeners to add);
checked inbound, that same metadata is the emission whitelist. Nothing
new to author; enforce what's already computed.

Rules, in checking order:

1. **Node exists and belongs to this connection's tree** — ids from
   another session or stale post-NodeRemove ids are rejected
   (per-connection id table, already in the sync core).
2. **Signal is handler-declared on that node** (the subscription set).
   Forged `clicked` on a node with no `onClicked`: rejected.
3. **Interaction-disabled state enforced server-side.** A real browser
   fires no click on a `disabled` button and nothing in a
   `visible: false` subtree — a forged frame can. Emissions and
   input-writes against a currently-disabled or hidden node are
   rejected; the server owns those properties, so it's a property read
   at dispatch time. Without this, "disabled until confirmed" is a lie.
4. **Property writes only to declared input-owned properties** of the
   element type (§9.4a table flag: `value`, `checked`, …). Any other
   property name: rejected regardless of payload.
5. **Payload validation against the table**: §9.5a field types, unknown
   fields dropped, size caps on strings/arrays (a 100 MB `value` is a
   memory DoS, not a form submission), §9.1a epoch fields sane.
6. **Rate limit + violation policy.** Per-connection frame-rate cap (a
   frame flood is a CPU DoS on a CM4); rule 1–5 failures are logged and
   counted, repeated violations close the connection. A well-behaved
   patcher never trips these.
7. **Hook signals (§9.8a) ride the same path** — `ctx.emit` names must
   be declared signals on the hook's element; rule 2 covers it, no
   separate mechanism.

**One choke point:** the sync core's inbound decoder, driven by data it
already holds (per-node handler metadata, codegen table,
per-connection id map, live property state). Zero per-app security
code — writing `onClicked` buys the whole stack implicitly.
Vocabulary-neutral, so the Tui scene seam inherits it; this is the
answer to tui-remote §10.7.

**Not enforced by the framework:** application semantics (double
submits, racing valid clicks). The contract stops at "only interactions
the rendered UI genuinely offers can occur."

### 9.10a Naming (decided)

Four small decisions:

1. **Module URI: `Wui`.** Symmetric with `Tui` (terminal UI / web UI) —
   the three-worlds story tells itself; unique grep token; already the
   de-facto name throughout this plan and the C++ sketches
   (`WuiElement`, `WuiRepeater` — the C++ prefix follows the module).
   Rejected: `Web` (generic; muddles with Qt's `QtWeb*` family;
   ungreppable), `Dom`/`Html` (accurate for Layer 1 only —
   `Router`/`Fetch`/`Viewport` and Layer 2 aren't DOM).
2. **Element casing: capitalize the tag verbatim.** `<ul>`→`Ul`,
   `<a>`→`A`, `<h1>`→`H1`, `<textarea>`→`Textarea` (no camelCase
   invention inside one-word tags). Web devs think in tags
   (insight 2: embrace HTML, don't rename it); the rule is mechanical
   and codegen-friendly. Collisions with Tui names (`Input`, `Table`,
   `Label`) are a non-issue — different import; qualify on dual import.
   `Element { tag: "dialog" }` stays as the unmirrored-tag escape hatch.
3. **Attributes: named after the DOM property, not the HTML
   attribute.** `tabIndex`, `colSpan`, `maxLength` — simultaneously QML
   camelCase convention and what web devs type in JS daily; the §9.4a
   table's attribute-vs-property routing column already thinks in
   DOM-property terms.
4. **Signals: Qt past-tense.** `clicked`/`changed`/`submitted`
   (`onClicked`), not web `onClick` — consistency with Tui/QtQuick
   muscle memory across qorejs; the patcher's event encoder maps DOM
   `click`→`clicked` in its §9.5a table anyway. A web dev adapts in a
   minute; two signal conventions in one ecosystem grate forever.

### 9.12a Client-homed capability elements — the interface (decided 2026-12-16)

The few Web APIs that exist only in the browser (position, clipboard,
notifications, audio — §2.6 bucket 4) become non-visual elements of the
document, homed in the browser and mirrored inward: the reversed-home twin
of the tui-remote §6.3 proxy. Decided here: the interface (1–5), the
permission flow (6–9), disconnect and multi-viewer semantics (10–14).

1. **A plain QML component in `lib/wui/elements/` on a WuiElement node**
   with a fixed, framework-named hook (`hook: "qore.position"`) and its
   client half served from the module's `web/` folder (`scripts:`, §9.14).
   Everything it needs already exists — ins/rm lifetime, re-dump after a
   reconnect, the §9.18a route projection, rule 7 checks (§9.9b),
   `push()`/`received()`, `emit()` — so **no new frame type and no new
   C++**. Its place in the tree means something: under a Route it exists
   only for viewers on that route, so the browser asks for a permission only
   where a page needs it. The node stays `visible: true` and hides itself
   with `css: {display: "none"}` — rule 3 drops events from a hidden
   subtree, so an element placed inside a hidden panel goes quiet
   (documented, intended). Rejected: a non-node QObject with its own
   channel — it would duplicate lifetime, projection and the whitelist.

   ```qml
   // lib/wui/elements/PositionSource.qml (sketch)
   WuiElement {
       tag: "span"; css: ({display: "none"})
       hook: "qore.position"; scripts: ["_qore/mod/Wui/position.js"]
       property bool active: false
       attrs: ({"data-active": active})
       readonly property var position: d.position
       signal _report(var p)                 // hook -> device, internal
       on_Report: (p) => d.position = p
       QtObject { id: d; property var position: null }
   }
   ```

2. **State flows inward through an internal hook signal** that the
   component itself handles, writing its own `readonly` properties. The
   §9.8a rule "hooks never write properties" holds — the element writes
   them, rule 7 validates the frame. Rejected: declaring the properties
   client-writable in the schema — epochs model "server beats a draft",
   meaningless for sensor data, and rule 4 would widen. The always-handled
   signal always carries traffic, so the config property `active` gates
   it: the hook watches only while active.

3. **Four kinds of member.** *Config* (device → browser): plain
   properties mirrored as `attrs`, read by the hook in `mounted()`/
   `updated()` — state, so they survive a reconnect. *State* (browser →
   device): `readonly` properties (`position`, `available`, the permission
   state once settled). *Actions*: methods that `push(name, {seq, …})`
   and return a **Promise** settled by the hook's `_reply({seq, ok,
   value|error})` — no per-call result signals for the app to correlate.
   A push reaches every browser on the page, so until the multi-viewer
   semantics are decided the first reply settles the Promise and later ones
   are dropped. *Events* (browser-initiated): public signals
   (`clicked` on a notification).

4. **Names: Qt's where Qt has a QML counterpart, Web's otherwise.**
   `PositionSource { active; position.coordinate.latitude }`,
   `SoundEffect` / `MediaPlayer`, `Clipboard.text` follow the repo's
   design principle and let a future native client
   (`plans/wui-native-client.md`) back the same types with QtPositioning /
   QtMultimedia; `Notification` has no Qt counterpart and keeps the Web
   name. Only the subset the browser can supply, under Qt's property names —
   no half-copy of Qt's enums and validity flags.

5. **Same `import Wui`** — a few hundred bytes of QML plus a qrc script
   each; no `Wui.Device` module.

**Permissions (decided 2026-12-16).** A capability fails two ways the app
must see: the browser refuses (user said no, insecure context, no API), or
the call came at the wrong time (it needed a recent click).

6. **One permission shape for every element**: `readonly property string
   permission` — `"unknown" | "prompt" | "granted" | "denied" |
   "unavailable"` — plus `reason` (`"insecure"`, `"unsupported"`,
   `"needs-gesture"`, `"not-focused"`, `"denied"`, `"hidden"`,
   `"disconnected"`, or the browser's error name). The hook reads
   `navigator.permissions.query()` where the name is supported and follows
   its `onchange`; elsewhere (Firefox has no clipboard names) it infers the
   state from outcomes. `denied` is sticky in every browser — no re-prompt,
   only the user's site settings undo it; the app shows a hint.

7. **The prompt fires on first use, no `request()`.** Config-driven
   elements prompt implicitly (`PositionSource { active: true }` →
   `watchPosition`); gesture-gated ones prompt from a click (rule 8).
   Browsers mute prompts with no context, so a prompt on use is also what
   they want.

8. **Gesture-gated actions bind to the parent's click, in the browser.**
   A device round-trip (click → `ev` up → handler → `push` down → hook)
   usually fits the transient-activation window on a LAN (Chrome/Firefox
   ≈ 5 s), but misses it on a slow link (the BLE seam), behind a blocking
   handler, or on Safari — random failures on exactly the phone home. So
   an element with a transient-activation action (`clipboard.writeText` —
   measured 2026-12-16: Chrome 156 wants a fresh click too, plus a focused
   document; `Notification.requestPermission`) offers a declarative
   form: the hook listens to its node's DOM parent's `click` and runs the
   action INSIDE that handler, with data already element state in the
   browser; the result comes back as a public signal. No element reference
   crosses the wire — the parent is the hidden node's DOM parent.

   ```qml
   Button { text: "Copy log"
       Clipboard { text: log.text; copyOnClick: true
                   onCopied: (r) => toast.show(r.ok ? "copied" : r.error) } }
   ```

   The method form (`writeText(s)`) stays for actions with no gesture rule;
   when a round-trip call fails with `NotAllowedError` the hook reports
   `reason: "needs-gesture"` instead of failing silently. Sticky-activation
   APIs (audio `play()`, `vibrate`) need only some earlier click: an audio
   element unlocks itself on the first click anywhere on the page (one
   capture listener; on iOS that click also starts the element / resumes the
   AudioContext).

9. **Insecure context is the common first failure.** Geolocation,
   clipboard and notifications exist only in a secure context (https or
   localhost); over `http://cm4.local:4242` every such element reports
   `unavailable` / `"insecure"`. The host logs one line when it serves
   http on a non-loopback bind and the first document instance uses a
   capability element (the startup probe only compiles, so "uses" is known
   per instance) — needs https,
   `QOREJS_TLS_CERT`/`QOREJS_TLS_KEY` or a `qorejs-ca` private CA — beside
   the page QR code. Docs note: a grant belongs to an origin (scheme + host
   + port), so a grant on one per-interface IP address does not carry over
   to `cm4.local`, and a re-pair can change the origin.

**Disconnect and viewers (decided 2026-12-16).** Ground truth: a
per-connection document outlives its browser only for the grace period
(`QOREJS_WEB_GRACE`, 30 s), then dies with its elements; on a resume,
adopt-and-patch keeps the browser's hook instances (a running
`watchPosition` survives) but what they emitted during the outage is lost;
a `push()` with nobody watching reaches nobody; and a phone's background tab
stops sensors while the socket may stay up.

10. **No browser attached → `available = false`, `reason =
    "disconnected"`; state keeps its last value.** `position` carries its
    own `timestamp`, so the app judges age; nulling it would make bindings
    flicker over a short outage.

11. **Actions reject at once with `"disconnected"`** — when the viewer
    leaves mid-call, or when called with no viewer. No replay on resume:
    an action is an event, and a late copy or notification is worse than a
    failed one.

12. **Resume re-reports through a new optional hook callback,
    `resumed()`**, which the patcher calls after adopt-and-patch's `ready`.
    Framework hooks resend their full state (permission, last value) and
    the device sets `available` back. The one client change §9.12a needs;
    app hooks get it too. Rejected: the device `push("resync")` on attach —
    an extra round-trip, and it depends on how push and resume are ordered.

13. **A hidden page reports `available = false`, `reason = "hidden"`**
    (`visibilitychange`), and re-reports on visible — a frozen sensor
    behind a live socket must not look current.

14. **Broadcast (N viewers, one document), by member kind.** *Config* is
    document state — the same for all. *Click-bound actions* (rule 8) run
    only in the clicked browser; their result signal comes from it.
    *Method actions* called inside an event handler go to the acting peer
    only (the `showModal()` precedent, §9.15a); called outside one (a timer,
    a device event) they go to every viewer — an alarm `Notification` or
    `SoundEffect` should reach everyone — and the Promise resolves on the
    first success, rejecting only when every viewer failed or left (this
    replaces rule 3's interim "first reply wins": the first reply could be
    another viewer's `needs-gesture`). *Events* come from whichever browser
    fired them. *State* (`position`) is refused for now: on a broadcast
    page a state element stays `unavailable` / `"broadcast"` and logs one
    line. Rejected: last writer wins (the position flips between phones);
    deferred: one source viewer (first to grant, next on leave, a `viewer`
    property says whose) — a policy no app has asked for yet.

**Slice 1 LANDED (2026-12-16): the mechanism + `Clipboard`.**
`lib/wui/capabilities/Capability.qml` (the shared device half: permission /
reason / available, Promise actions via `_call`, reject on detach, the
broadcast rules for permission and first-success) and `Clipboard.qml`
(`text`, `copyOnClick`, `copied`, `writeText()`); the browser half
`lib/wui/web/capabilities.js` (one `capability(spec)` helper —
secure-context and API probes, `permissions.query` + `onchange`,
`visibilitychange`, `resumed()`, the NotAllowedError split into
needs-gesture / not-focused / denied — then `Wui.hook("qore.clipboard")`).
One C++ accessor, `Element.findPage()` (the component reads
`viewers` / `broadcast`); one patcher change, the `resumed()` hook callback
(rule 12). The host warning of rule 9 in `serve-web-host.js`. Tested by
`wui-dom-check.js caps` (fixtures/wui-capabilities.qml: both forms,
needs-gesture, hidden, a drop rejecting the pending call, resume
re-reporting, insecure) and, under `QOREJS_WEB_SMOKE=1`, in headless Chrome
(`CDP_USER=1`: focused page, clicks as user gestures — both forms copy).
Example: `examples/wui/capabilities.qml`; docs: docs/wui/README.md
"Capability elements". Phone-checked 2026-12-16 on Chrome 159 Android
(localhost over `adb reverse`): granted, both forms copy (the device round
trip lands inside the click's activation window), lock/unlock → hidden and
back in ~10 ms with the socket kept. Two dependent bindings (`reason` +
`available`) step through one intermediate value within the same
millisecond — plain QML binding order, left as is.

**Slice 2 LANDED (2026-12-16): `Notification`, `SoundEffect`, the
acting-viewer routing.** Rule 14's "to the acting peer inside a handler"
needed one C++ seam after all (rule 1 said none): `Element.push(name, data,
viewer)` plus `Page.actingViewer()` (a per-peer serial, 0 outside a handler)
and `Page.hasViewer(v)`. `Capability._call` sends to `actingViewer()` on a
broadcast page; a call to one viewer rejects on that viewer's failure or
departure alone. The same seam is public for app hooks (docs/wui/README.md).
- `Notification` (`title` is the base element's, `body`, `tag`, `icon`,
  `requireInteraction`, `requestOnClick`, `show(options)`, `activated`):
  `new Notification()` where it exists; on `TypeError` (Chrome on Android:
  "Illegal constructor") `registration.showNotification()` through
  `web/notification-sw.js` (scope `/_qore/mod/Wui/`, controls no page),
  whose `notificationclick` posts `{page, key, tag}` to every window and
  focuses the first — the owning hook emits `activated`. Known gap: the SW
  focuses the first window, not necessarily the one that showed it.
- `SoundEffect` (`source` as a string — a QML `url` would resolve against the
  .qml file — `volume`, `muted`, `loops` with `enum Loop { Infinite = -2 }`,
  `playing`, `play()`, `stop()`): one `<audio>`; permission `"prompt"` until
  sticky activation, then `"granted"`; the first click/keydown/touchend
  anywhere plays it muted and pauses it (iOS), unless a real play is
  sounding. `playing` is per connection (false on a broadcast page).
- Both keep `available` on a hidden page (spec `hiddenOk`: rule 13 is about
  frozen sensors, and an alarm is for a page nobody looks at); audio's
  NotAllowedError checks `hasBeenActive` (spec `sticky`), not `isActive`.
- Dashboard alarms: load ≥ cores (adjustable), memory ≥ 90 %, temp ≥ 80 °C
  with hysteresis, raised from the sampling Timer (every viewer); "Test
  alarm" from a click (the clicker only); the header's "alerts" button holds
  the `Notification { requestOnClick }`; sound `web/alarm.wav` (generated
  two-tone, 13 KB). Sound works over plain http, notifications do not.
- Tests: `caps` grew Notification (prompt → requestOnClick → granted, show
  options, activated) and SoundEffect (needs-gesture, muted unlock, loops,
  stop, stays available hidden); new `caps-bcast`
  (fixtures/wui-capabilities-bcast.qml, two viewers): a click's call reaches
  one browser, a Timer's both and settles once, a one-viewer call rejects on
  its failure and on its viewer leaving while the other stays.
- Edge noted: `stop()` from an "acknowledge" button reaches only the clicker
  on a broadcast page — call it via `Qt.callLater` to reach everyone.
- Phone-checked 2026-12-17 on Chrome 159 / Android 17 (localhost over `adb
  reverse`): SoundEffect unlock + play/loop/stop fine. Notification found two
  bugs, both fixed: (1) `navigator.serviceWorker.ready` never resolves — it
  waits for a worker whose scope covers the PAGE, ours is scoped
  `/_qore/mod/Wui/` — so the call hung until the socket dropped
  ("disconnected"); now the hook waits for the registration `register()`
  returned to activate. (2) A Timer's `show()` before any grant asked with no
  click; Chrome counted the unanswered questions and blocked the site
  (permission "denied", not lifted by CDP `Browser.setPermission` — only the
  user's site-settings reset). Now `show()` with permission "default" and no
  user activation fails `needs-gesture` without asking. After that: shown
  through the service worker, the click came back as `activated` and brought
  Chrome forward. No pop-up on that phone — a Do Not Disturb schedule and a
  site channel the user had set to low importance: Android's settings, not
  ours (docs note added).

**Slice 3 LANDED (2026-12-17): `PositionSource`, the broadcast refusal of
state, the field log.** `PositionSource` under Qt's names: `active` (config —
`watchPosition` only while true, so the prompt comes with the first
activation, rule 7), `start()`/`stop()`, `updateInterval` (the hook sends at
most one fix per interval, the latest winning), `preferredPositioningMethods`
(Qt's enum values as signed ints; any satellite bit = `enableHighAccuracy`,
the default All included), `valid` (= `available`), `position` in Qt's
Position shape with unknowns as NaN and `coordinate.isValid` +
`coordinate.distanceTo()` (haversine, QGeoCoordinate's mean radius) attached
to the plain object — rule 4's "no half-copy of validity flags" kept to
`isValid`. `update(timeout)`: one `getCurrentPosition`, a Promise of the new
position, also while inactive. Errors map to reason `denied` (permission
denied, `available` false) / `position-unavailable` (`available` false) /
`timeout`; a later fix restores granted/available. Hidden → rule 13 applies
(no `hiddenOk`); `resumed()` re-sends the last fix.
- Rule 14's state refusal is generic in `Capability.qml`: `_stateElement`
  + broadcast → permission `unavailable`, reason `broadcast`, actions
  rejected, `data-active` never set (the browser is never asked);
  `PositionSource` logs one line.
- Found while rendering the field log: `Clipboard.text` shadows the base
  element's `text` (sync reads properties by name), so since slice 1 the
  text travelled as the hidden node's content AND in `data-text`. Now the
  hook copies `textContent`; `data-text` is gone.
- `examples/wui/field-log.qml` (+ web/field-log.css): track points every
  10 m of movement from fixes ≤ 50 m accuracy, named marks (from the current
  fix, else `update(15000)`), total distance via `distanceTo`, CSV through
  `Clipboard { copyOnClick }`, appended to `$FIELD_LOG` when set.
- Tests: `caps` + PositionSource (watch only while active, high accuracy,
  fix → position, interval collapse, update() + distanceTo, denied and back,
  clearWatch, hidden); `caps-bcast` + refusal (never watched, update()
  rejected, exactly one log line); rung1 renders the field log.
- Phone-checked 2026-12-19 on Chrome 159 / Android 17 (localhost over `adb
  reverse`, field-log): prompt on first activation, real GPS fix (14 m),
  track, Mark with note, Copy CSV, `FIELD_LOG` append, resume after a
  locked phone — all fine, no fix needed.

### 9.13a Reconnect, session lifetime, first paint (decided)

9.7 and 9.13 are one mechanism underneath: "hydrate a server-known tree
into existing DOM" (adopt-and-patch) serves both SSR first paint (adopt
DOM that came from HTML) and reconnect resync (adopt DOM from the
previous session). Hence decided together.

**v1 (all dumb on purpose):**

1. **First paint: blank-until-connected.** No SSR. On the LAN-to-CM4
   niche, WebSocket handshake + full NodeInsert dump is tens of ms —
   imperceptible. SSR needs an HTML serializer + `data-wid` id stamping
   + the adopt path; deferred as one combined feature with
   adopt-and-patch resync.
2. **Grace timeout.** The engine survives disconnect for a configurable
   grace period (~30–60 s default), then tears down. Covers wifi blips
   and page reloads; laptop-overnight gets a fresh session. Session
   token issued at first connect; patcher auto-reconnects with backoff
   presenting it — token valid + engine alive → resume, else new
   instance.
3. **Resume = full re-dump.** tui-remote §9.5's rule verbatim
   ("Reconnect = full re-dump"): server resends the whole tree, patcher
   discards DOM and rebuilds. Dumb resync doubles as gap catch-up — no
   frame sequence numbers, no missed-update detection needed. Cost:
   client-local state (focus, scroll, caret) lost; mitigated by:
4. **Client-side form recovery** (LiveView's trick): the patcher
   snapshots input-owned property values before discarding the DOM and
   re-applies them after rebuild, honoring §9.1a epochs (a deliberate
   server write during the outage — higher epoch — wins over the
   recovered draft).
5. **Outage UX: veil + drop.** On disconnect the patcher overlays a
   "disconnected" veil and drops interaction; queued-and-replayed
   clicks against moved-on server state are the double-submit factory.
   Nothing is queued.

**Design posture inherited from LiveView:** session UI state is
disposable; durable state belongs in `Sql`/`Fs` (the server home makes
this natural — §2.6 bucket 3); form drafts are recovered client-side.
That is what lets the grace timeout stay short and resume stay dumb.

**Deferred (one combined feature):** adopt-and-patch — patcher keeps
the DOM, diffs the re-dump against existing nodes by id, touches only
mismatches (preserves focus/scroll/caret through resync) — plus SSR
first paint, which is the same adopt path fed from serialized HTML.
(Both landed: §11.10, then §9.13b/§11.11.)

### 9.13b Server-side first paint (decided 2026-10-04)

The page request renders the document; the socket then resumes it.

1. **Render = a session made for the request.** The host creates the tab's
   `Session` while answering the GET (no channel yet), calls
   `Page.render(href, breakpoint)` and splices the result into the shell:
   HTML with `data-wid` stamps in `#wui`, the stylesheets in `<head>`, and a
   `#wui-boot` JSON with the session id and the hydration state (the schema
   and the dump's `ins` frames). The session then waits for its socket like a
   detached one, for 10 s. Rendering is budgeted (§11.11 "SSR budget"): only a
   browser navigation, at most 4 waiting per peer, half the engine cap in all.
2. **Hydrate = replay the dump against existing DOM.** The patcher runs the
   embedded `ins` frames through its normal path, taking each element by
   `data-wid` instead of creating it, and re-applies every prop. The server
   HTML is therefore a first paint only and never has to be exact: a
   difference costs a patch, not correctness. `html` markup is rebuilt by the
   patcher's own sanitizer; raw-text tags (`script`, `style`, …) are not
   server-rendered at all.
3. **Connect = resume.** The page's session id is the tab's; the socket
   presents it as `?resume=`, the host re-attaches, and adopt-and-patch
   (§11.10) reconciles what changed between render and connect. A draft typed
   before the socket opened is recovered by `_snapshot`/`_recover` as on any
   resume.
4. **Reload keeps the instance** (the user's call: reload-resume stays, as
   §11.8 documented it). A GET cannot carry `sessionStorage`, so the tab
   leaves its id in a 10 s `wui_resume_<port>` cookie on `beforeunload`
   (Chrome sends the next request BEFORE `pagehide`) and `pagehide`; the GET
   renders THAT session and spends the cookie. The cookie is per origin, not
   per tab: two simultaneous reloads, or a new tab within 10 s of a closed
   one, can pick the other's session — the existing ping (§11.8) and a
   non-resumed reset turn that into a fresh instance or a harmless takeover.
5. **What the server cannot know, it guesses; the browser corrects.** A
   path-mode Router renders the requested path; a hash route cannot (the
   fragment is not sent), so it renders the location the tab reported last
   (a `wui_loc_<port>` cookie, like the breakpoint's) and is patched after
   `env` — with the veil held first when the address bar disagrees with the
   guess (the render carries `loc`, the route's href, to compare). A Viewport
   renders the index the tab reported last (`wui_bp_<port>` cookie), else its
   fallback.
6. **When the shell stays empty:** `--no-ssr`; a credentialed host and no
   valid session cookie (the login form needs the empty shell anyway);
   `QOREJS_MAX_SESSIONS` reached; and a Host header that is not an IP
   literal, `localhost` or on `QOREJS_ALLOW_ORIGIN`. The last is new
   security surface: a page request carries no `Origin`, so a DNS-rebinding
   page could read the document by a same-origin fetch to its own name —
   before SSR the shell it got was empty and the Origin-checked socket the
   only way to the content.
7. **Broadcast** renders the shared document and gives it a fixed id; the
   host now sends broadcast tabs a `session` frame too, so a reconnect of a
   broadcast tab adopts instead of rebuilding.

### 9.15a Dialog (decided: element + built-in imperatives)

Forced by the dashboard's kill-process confirm (a destructive action whose
target comes from the URL, on a shared screen where an inline second click
can race another viewer). Three shapes were on the table — inline keyed
delegate (unchanged, still the default), a `showModal()` built-in like
`focus()`, a hook — and the built-in wins for the same reason focus did
(§11.7 d): TodoMVC could not be built without focus, and a confirm that must
block cannot be built without showModal.

- **`Dialog`** is a schema element (`tag: "dialog"`, events `closed` ← dom
  `close`, `cancelled` ← dom `cancel`). Deliberately **no `open` property**:
  modality is an imperative per-viewer action, not document state (§9.17's
  mirror image — an `open` prop would make one viewer's confirm everyone's).
  A non-modal always-open dialog remains `Element { tag: "dialog"; attrs:
  ({ open: true }) }`.
- **`Element.showModal()` / `close()`** sit beside `focus()` and follow its
  whole mechanics: down frame `{t:"modal",id,show}`, held on the element
  until its `ins` reaches a live peer, routed to the **acting peer** when the
  call answers that viewer's event (the confirm that answers a click is the
  clicker's) and broadcast when server-initiated. `WuiElement` refuses a
  non-dialog tag with a one-time warning; the patcher guards
  `typeof el.showModal === "function"` and never lets the call throw.
- Consequence worth writing down: a document-initiated modal (a delegate's
  `Component.onCompleted`) is an **action**, exactly like `push()` — the peers
  live at that moment get it (the first peer's dump flushes it), a later peer
  never does. A confirm that every JOINING viewer must see is document state
  (a `visible` overlay), not a modal.
- `cancelled` is informational: the patcher does not preventDefault the
  `cancel` event (no veto), `closed` is the truth — it fires for Escape, the
  Cancel button's `close()`, and `close()` from any handler.

Tests: `wui-dom-check.js dialog` (fixtures/wui-dialog.qml, under
`--broadcast`: acting-peer routing, hold-until-ins, the later-peer miss,
Escape's cancel-then-close, the non-dialog refusal).

### 9.18a Per-viewer navigation (decided: Router.perViewer + a projected stream)

Forced by the dashboard under `--broadcast` (one shared document, viewers who
want different pages of it). `Router { perViewer: true }` — effective ONLY
under broadcast, ignored otherwise (a per-connection page has one viewer
already; its `loc` behaves exactly as before).

- **The registry stays the document's; each peer's stream is a projection.**
  Every `Peer` keeps its own `loc` (its env location on arrival, its `loc`
  frames after). The ROUTES live on the UNION of the locations — the
  document's path plus every peer's — so a route is instantiated while ANY
  viewer, or the document, is on it (`WuiRouter::locations()` /
  `setPeerLocations()`, maintained by the sync core; `WuiRoute::evaluate`
  iterates the union, the document's path deciding the params).
- **Projection rule**: a node knows the `WuiRoute` whose delegate subtree it
  is (the registry reads it off the slot bookkeeping `WuiElement::slotOf`;
  inherited down). `ins`/`rm`/`mv`/`prop`/`focus`/`modal`/`push` for that
  subtree reach only the peers whose `loc` matches the route's pattern;
  shared chrome (nodes under no route) reaches everyone as today. An `mv`'s
  index is per peer — among the siblings IT holds. A `rm` reaches the peers
  whose view HAD the node (each peer tracks the ids it was sent), so a route
  dropping because its last viewer left still tells that viewer.
- **`nav` is never rebroadcast.** A live peer's `loc` moves only that peer
  (`syncPeerView` diffs its stream: `ins` for what the new location shows,
  `rm` for what the old one had); the document's `path` follows the last
  writer. A server `router.navigate()` still moves EVERYONE (every peer's loc
  follows the nav frame its address bar just obeyed). A newcomer's env `loc`
  picks its own view — the nav-replace of a shared-route broadcast page is
  gone under perViewer, and its dump is view-filtered from the start.
- **Inbound rule 1 extends**: an `ev`/`set`/`hook` for a node outside the
  peer's view is a violation, however valid the frame itself is.
- **SSR threads the request's href** (`WuiPage::render` → `WuiSync::render(
  loc)`): a deep path renders ITS OWN projection — its route joins the union
  for the render and leaves it after; the document's path and every live
  viewer are untouched.
- **Escape hatch, v1**: a Route nested inside another route's delegate is
  DOCUMENT-routed — its nodes belong to the outer route's projection, and it
  evaluates against the document's path (which may leave it inactive while
  the outer route lives on a viewer's location alone).

Tests: `wui-dom-check.js peerroute` (fixtures/wui-peerroute.qml, under
`--broadcast`: the two-viewer split, A's move leaving B's node set untouched,
a tick inside a route reaching only its viewers, the keyed-Repeater reorder
with per-peer `mv`, the cross-view write refused, `bp` still ignored, the
document `navigate()` moving everyone, the newcomer's own view); rung1 also
greps the SSR deep path (`/other` renders only `/other`'s route).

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
   Two riders: V4 lacks object spread, so the update helper is
   `Object.assign` (quirk #37, §6.4); and fresh-array-per-change makes
   **keyed Repeater reconciliation a hard requirement** (§6.5), else
   every change floods the wire and destroys live DOM rows.
9. **First paint and reconnect are one mechanism** (§9.13a):
   adopt-and-patch hydration serves both; v1 ships the dumb halves
   (blank-until-connected, full re-dump + client-side form recovery)
   and the smart halves land later as one combined feature. Session UI
   state is disposable — durable state lives in `Sql`/`Fs`.
10. **Engine location is a per-app home axis, not a framework fork**
   (§3.1/§3.2/§4.1): option A is the same `Wui` module under a WASM host
   (with B′ compile-to-JS as its lighter-weight rival, §3.2),
   pure-local and pure-remote are degenerate cases of per-object homes,
   and C is the prefix of the mix — hence start with C, keep the item
   render side behind a backend seam, design the sync core around
   per-object home from day one.
11. **`Session` decides where the sync core lives** (§11.2): the host
   cannot walk a per-connection document, so the tree-sync is C++ inside
   the document's engine, behind a channel passed as an initial property —
   the screen seam's `ttyDevice` shape, which kept `lib/tui` ignorant of
   WebSockets and will keep `Wui` ignorant of `Qore.HttpServer`.
12. **The browser's first step is rung 0, not rung 4** (§11.1): the
   landed state seam already speaks JSON-over-WebSocket with authz; a
   browser client for it ships niche value now and burns down every
   browser-side unknown (cookie auth, qrc serving, reconnect) before the
   tree-sync is written.

### 9.19a Vocabulary completion: SVG + stateful HTML (LANDED 2026-12-19)

Audit after §9.12a: 39 typed elements; `Element { tag }` reaches any other
tag, but (1) **SVG is impossible** — the patcher builds every node with
`createElement`, so `Element { tag: "svg" }` is an inert HTMLUnknownElement,
and (2) stateful HTML with no typed element cannot write back. One slice:

**1. SVG namespace — inherited, not tabled.** The namespace of a new node is
decided in `_ins` from its parent: `svg` starts SVG; a child of an SVG node is
SVG; `foreignObject`'s children go back to HTML. So the generic
`Element { tag: "linearGradient" }` inside an `Svg` just works — the schema
needs no per-tag namespace flag. Consequences in the patcher:
- `createElementNS(SVG_NS, tag)`; tags are case-sensitive (`linearGradient`,
  `foreignObject`) — the hydrate/adopt tag compare becomes case-insensitive
  (`tagName` keeps SVG case, the frame's tag is verbatim).
- `class` route: `el.className` is a read-only `SVGAnimatedString` on SVG →
  `setAttribute("class")` for SVG nodes.
- `prop` route on SVG: every typed SVG attribute is `route: attr` with an
  exact `attrName` (`viewBox`, `stroke-width`) — no DOM-property writes.
- `html` route on an SVG node: refused (warning once), the sanitizer is HTML.
- `visible` (inline `display:none`), `css`, `attrs`, events, hooks: unchanged
  (SVGElement has `style`, `addEventListener`).
- SSR: the HTML parser namespaces inline `<svg>` itself and fixes attribute
  case; `wui-html.cpp` only needs `isVoid` untouched and self-closing NOT
  emitted (`<circle ...></circle>` is valid in HTML-embedded SVG).

**Typed SVG set** (tag-verbatim capitalization, §9.10a): `Svg` (viewBox,
width, height, preserveAspectRatio), `G` (transform), `Path` (d), `Circle`
(cx, cy, r), `Ellipse`, `Rect` (x, y, width, height, rx, ry), `Line`,
`Polyline`/`Polygon` (points), `Text` (x, y, textAnchor → `text-anchor`;
content via the base `text`). Presentation attrs shared by all shapes typed
on each (fill, stroke, strokeWidth, opacity, transform) — CSS classes remain
the preferred styling. Rest (`Defs`, gradients, `Use`, `ClipPath`) via
`Element { tag }`. `Text` shadows nothing (no QtQuick in Wui).

**2. Stateful HTML:**
- `Details` — `open` (bool, prop, **owned**), `toggled(bool open)` on DOM
  `toggle` (new extractor `open`); `Summary` plain.
- `Progress` — `value`, `max` (real, prop; `value` unset = indeterminate,
  hence `var`, §9.17).
- `Meter` — `value`, `min`, `max`, `low`, `high`, `optimum` (real, prop).
- `Fieldset` — `disabled` (bool, prop: disables the whole group); `Legend`.
- `Optgroup` — `label` (attr), `disabled`; `Datalist` (wired to an `Input`
  through `attrs: ({ id: … })` / `attrs: ({ list: … })` — no typed DOM id).

**3. Plain tags, codegen only:** `Br`, `H5`, `H6`, `Dl`, `Dt`, `Dd`,
`Blockquote` (cite), `Figure`, `Figcaption`, `Caption`, `Tfoot`, `Kbd`,
`Sub`, `Sup`, `Mark`, `Time` (dateTime → `datetime`), `Abbr`, `Output`.

**Landed as written**, with two notes: the dashboard gauge draws its arc as
a `stroke-dasharray` on a `Circle` (simpler than a `Path` arc; through
`attrs`), and SSR needed no change at all — the HTML parser namespaces
`<svg>`, restores `viewBox`/`foreignObject` case, and the hydrate tag
compare is now case-insensitive. Tests: `wui-dom-check.js vocab`
(`fixtures/wui-vocab.qml`) in rung1 — namespaces incl. a generic
`linearGradient` and foreignObject's HTML child, class via setAttribute,
exact-case attrs, bound `d`, unset `Progress.value`, `Details` write-back +
`toggled`, SVG/details in the first paint.

**Out:** `Audio`/`Video` (typed play state — wait for a use; `SoundEffect`
covers alerts), `Iframe`, MathML.

**Proof (examples are stress-tests):** the dashboard gets an SVG ring gauge
per metric (a `Path` arc whose `d` binds to the value, threshold colour by
class) and the alarm panel goes into a `Details`; memory as a `Meter`.
**Tests:** `wui-dom-check.js dom` — fake DOM grows `createElementNS` +
`namespaceURI`; check svg/child/foreignObject namespaces, `class` via
setAttribute, `viewBox` exact case, `Details` write-back + `toggled`; `ssr`
— an Svg renders and adopts without rebuild; codegen `--check`.

## 11. 2026-10 refresh — what the landed seams change

### 11.1 Rung 0 — a browser on the EXISTING state seam (LANDED 2026-10-02)

> **Status (2026-10-02): slice 1 landed** — everything below except browser
> auth. `lib/web/device-client.js` (served at `/_qore/`) + the generated page
> `lib/web/auto/index.html` (`/_auto/`, and `/` by default), both qrc-embedded;
> the three page sources with the fail-fast rule; the veil; reconnect with
> same-hash resume / stop on change / stop on 4001-`unauthorized`. The plan's
> `hello` was NOT put in the client (a browser has nowhere safe to keep the
> token — that is slice 2's cookie). Two things landed that the text below
> did not anticipate: (a) **every host now refuses a foreign `Origin`, even
> zero-config** (`installAuth`, both seams) — a device page made CSWSH
> concrete; the device's own page passes only when addressed by **IP literal
> or `localhost`**, because DNS rebinding forges a matching `Host` for a name
> (a `cm4.local` deployment lists itself in `QOREJS_ALLOW_ORIGIN`); (b)
> `serveStatic` serves `:/` roots as-is — no C++ was needed. Tests:
> `tests/tui/test-wui-rung0.sh` + `wui-client-check.js` (the library run in
> qorejs through a browser-WebSocket shim — §11.4 tier 1) +
> `QOREJS_WEB_SMOKE=1` headless Chrome. Docs: `docs/tui/15-device-state.md`
> "Browser UI".
> **Slice 2 LANDED (2026-10-02): cookie auth** — §9.9a gaps 1+2.
> `/_qore/login` trades an EXISTING deployment credential (a
> `QOREJS_REMOTE_TOKENS`/`_ACL` token, or the legacy `QOREJS_REMOTE_TOKEN` as
> `@`) for an `HttpOnly`/`SameSite=Strict` (`Secure` under TLS) cookie named
> `qore_session_<port>` (browsers scope cookies by host, not port); value =
> principal + expiry + HMAC-SHA256 over both AND the principal's current token,
> so a rotated token kills its sessions. Key = `QOREJS_WEB_SECRET`, else random
> per process. `installAuth(server, warn, sessions)` accepts the cookie only
> beside an acceptable Origin and refuses a cookie-less browser at the upgrade
> (401) on any credentialed host. Gap 2 closed by a one-method C++ change:
> `JsWebSocket.requestHeaders()` — Qt copies the handshake headers onto the
> accepted socket, so the `ws()` handler re-verifies the cookie and the authz
> host `authenticate()`s the peer with no `hello`. Client: a connect that fails
> before any frame probes `GET /_qore/session` (a refused upgrade and a down
> device are the same bare 1006 in a browser), 401 ⇒ `unauthorized`;
> `login`/`logout`/`session`; the auto page shows a login form. Two side
> findings: a response descriptor's `headers` REPLACED the header set and
> dropped `type`'s Content-Type (fixed — headers now add); HMAC needed a
> `QMessageAuthenticationCode` binding (Qt name, `QCryptographicHash` shape).
> Not done: rate limiting beyond a 300 ms failed-login delay (remote-authz §7),
> session revocation short of rotating the token/secret, re-checking a live
> socket when its cookie expires.

The state seam (`--serve-state device.qml`) already publishes any QML
object's properties, methods and signals as JSON over a WebSocket, with
multi-client fan-out, per-peer ACLs, TLS and a log channel. A browser can
speak that protocol *today* with one small client library —
`wui/device-client.js` (~200 lines: `hello`, `iface`/`dump` →
a plain JS object with `on("prop", …)`, `set(name, v)`, `call(m, …args)
→ Promise`, auto-reconnect with the same-hash resume rule) — and a plain
HTML/CSS page (or Alpine/petite-vue for binding sugar) against it.

That is not QML in the browser, and it doesn't replace WUI. It is the
**mix** end of §4.1's home axis, pre-built: state homed on the device,
the whole UI homed on the browser. Why it should come first:

1. **Immediate niche value** — a CM4 config/dashboard UI for any existing
   `device.qml`, with zero changes to the device document (the host gains
   HTTP routes + the cookie policy; the document gains nothing).
2. **It de-risks every browser-side unknown WUI shares**, before the
   tree-sync exists: cookie auth through `setWebSocketAuth` (§9.9a gap 1),
   upgrade-identity correlation (gap 2), serving the client from qrc (no
   installed `lib/*.js` — the deployment hole the state seam already hit
   once), reconnect/veil UX (§9.13a), Origin enforcement, wss with a
   device-generated CA.
3. **It hardens the state seam against a non-qorejs client** — a second
   implementation of the protocol is what keeps it honest (§4's own
   argument, applied one rung up).

**Where the page comes from (decided 2026-10)** — three sources, first
present wins:

1. **`--web-root <dir>` flag** — deployment overrides the document,
   the same split as `remote-authz` (deployment says *who*, document
   says *what*).
2. **`_webRoot` document property**, resolved relative to the
   document's directory — the document's own default UI. The `_` prefix
   is load-bearing: the state seam publishes every non-`_` member, so a
   plain `webRoot` would stream to every peer (and be peer-writable
   unless `readonly`).
3. **Auto-generated page** — rendered client-side from the `iface`
   frame: a form over the device's properties (typed inputs; writable
   ones editable, gated by the peer's ACL projection), a button per
   method, a live signal/log tail. The `cli.qobject` move, for a
   browser: any `device.qml` is browser-usable with zero HTML.

Rules:

- **A named root is authoritative.** A flag/property naming a missing
  directory, or one with no `index.html`, fails startup with a clear
  error — never a silent fall-through to the auto page (that would mask a
  typo behind a working-but-wrong UI). Same rule as the JLink plugin's
  explicitly named library path.
- **The auto page stays reachable at `/_auto/`** even when a custom root
  is set — the debug/rescue panel when the custom page breaks.
- **Static assets are public; data is gated.** HTML, `device-client.js`
  and the auto page carry no device data — everything arrives over the
  WebSocket, which sits behind the cookie + Origin gate (§9.9a). The
  login page must be public anyway, so only the upgrade is gated.
- Client library + auto page + login page are qrc-embedded (the
  deployment-hole lesson); a custom root is served from disk.
- Deferred: a per-principal web root (the screen seam's per-principal
  `doc` map, applied to pages) — only if a deployment asks.

Cost: the same one-file JS runtime §8 step 4 needs anyway gets its
transport/auth/reconnect half written and tested first; the patcher half
is added on top.

### 11.2 Where the sync core lives — decided by `Session`

§8 step 2 left the sync core's home open; `Session` now closes it. A
per-connection document runs in its own engine, and the host may hold
neither a `QJSValue` nor a pointer into that graph (`Session` exposes only
`get/set/invoke/on` over `QVariant`). A host-side JS sync layer walking
the tree — the way `serve-state-host.js` walks its single device object in
the HOST engine — is therefore impossible for per-connection WUI.

**So the sync core is C++, owned by the document's root (`Page`), inside
the session engine,** and talks to the outside through a channel object
passed as an initial property — exactly the screen seam's
`Session.load(url, {ttyDevice})` shape, where `lib/tui` never learned
about WebSockets:

```
host (JS, qorejs)                      session engine
  ws(path, handler) ──socket──▶  Session.load("app.qml",
                                   {channel: socket, principal})
                                       Page { … } ── C++ WuiSync:
                                         walk tree, connect NOTIFY,
                                         childEvent → ins/rm/mv,
                                         inbound whitelist (§9.9b)
```

`channel` is duck-typed by metaobject (`send(QString)` + a
`message(QString)` signal, invoked dynamically) so the `Wui` plugin does
NOT link `Qore.HttpServer` and stays pure Core+Qml. Broadcast mode is the
same `WuiSync` holding a peer list instead of one channel (§9.6a lessons).
The host shrinks to a `serve-host.js` sibling — hence a fourth remote
mode in the established pattern: **`qorejs --serve-web <app.qml>
[host:port]`**, qrc-embedded host + patcher + `index.html`, served by a
route that reads `:/` (not `serveStatic`, which needs a disk dir).

Frames: extend the state seam's lowercase `t:` vocabulary rather than
transliterating tui-remote §9.5's protobuf names —
`{t:"ins",id,type,parent,index,props,listen}` (`listen` = §9.5a's
subscribed-signal set), `{t:"rm",id}`, `{t:"mv",id,parent,index}`, then
the existing `prop`/`sig`/`set` with `id` = node id. One protocol family,
one browser client (§11.1) growing a patcher.

Neutrality (§4 status note): keep ids, frame shapes and the whitelist
vocabulary-free — they cost nothing — but don't abstract `WuiSync` for a
Tui client nobody has asked for. If rung 4 is ever built, it extracts.

### 11.3 Element classes — consider generating QML, not C++

§9.4a's codegen table can emit **tiny `.qml` element files** over one C++
`WuiElement` base (`Ul.qml` = `WuiElement { tag: "ul" }`, `Input.qml`
adding `property string value`, QML `enum Type {…}`) instead of ~40 C++
classes — the `lib/log-view` pure-QML-plugin precedent. The patcher's
behavior table could then be *derived at connect time* from the live
metaobjects (the `repl.interfaceOf` → `iface` frame precedent), with only
the facts a metaobject can't carry (attribute-vs-property route,
input-owned flag, HTML enum strings) kept in the table. Trade: QML-defined
types instantiate slower than C++ — irrelevant at form/dashboard scale,
worth one measurement on a CM3+ before committing. Either way the table
stays the single source of truth.

### 11.4 Testing story (absent until now)

The plan had none, and the browser is the hard part to test headless. Two
tiers, mirroring how the remote seams are tested:

1. **Mirror client in qorejs** — a JS frame-applier that maintains a
   plain-object DOM (`{tag, attrs, props, children}`) and speaks the
   inbound side, driven like `tests/tui/rung5-check.qml`. Covers the
   tree-sync, keyed reconciliation (the §6.5 acceptance test as an
   assertion on node *identity* across a toggle), the §9.1a races (with
   an injected delay), and the §9.9b whitelist (a hostile raw client, the
   `rung5-acl.js` pattern). No browser needed; runs in CI.
2. **Real-browser smoke**, env-gated like the Bluetooth live tier: a
   headless Chromium, if present, loads TodoMVC and checks the DOM. Only
   the patcher's DOM-specific behavior (property-vs-attribute routing,
   focused-input caret, `display:none` vs `[hidden]`) needs this tier.

### 11.5 Smaller corrections made in place

`Fetch` dropped and `Viewport` narrowed to `breakpoint` (§5.3); band-1
`visible`/`text`/`hook` given semantics and `tabindex` → `tabIndex`
(§9.4a); three sketch-vs-rule bugs fixed (§7); `Session`, JSON frames and
the auth hook marked landed (§8, §9.6a, §9.9a); the Tui scene seam's
weakened demand noted (§4).

### 11.6 Rung 1, slice 1 — LANDED 2026-10-02

`qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]`: §8 steps 2–4
as one thin vertical slice. What was built, and what it decided:

- **`lib/wui/`** — the `Wui` plugin, pure Core+Qml (loads under bare
  `qoreml`). ONE C++ base, `WuiElement` (registered as `Element`, the §5.1
  escape hatch): band-1 props as `MEMBER` properties, band-1 events, Tui-style
  `data` routing. **§11.3 taken: every other element is a generated `.qml`
  file** (`elements/Input.qml` = `Element { tag: "input"; enum Type {…};
  property string value; signal changed(string value, bool checked) }`),
  written by `lib/wui/codegen.js` from **`wui-schema.json` — the §9.4a
  table**. The table is also embedded in the plugin (the C++ whitelist reads
  it) and is the FIRST frame on the wire (the patcher reads it), so the
  browser holds no element table at all. A test runs `codegen.js --check`.
- **`WuiPage` + `WuiSync`** — exactly §11.2: the sync core is C++ inside the
  session engine, owned by `Page`, over a duck-typed `channel` (`send(text)`
  as QString/QJSValue/QVariant + a `message(QString)` signal, optional
  `closed`). Frames: `schema`, `reset`, `ins{id,parent,index,tag,props,
  listen}`, `rm`, `mv`, `prop{id,name,value[,epoch]}`, `ready` down; `ev`,
  `set` up. One `onNotify` slot for every mirrored property
  (`senderSignalIndex` names it). Child-list diffs (rm first, then a simple
  walk: ins new / mv misplaced) are in. At this slice only `destroy()`
  exercised them; the keyed `Repeater` (§11.7) uses them since.
- **Two findings worth keeping.** (a) `QObject::isSignalConnected` DOES see a
  QML `onClicked:` handler (a declarative connection) — that one protected
  call is the whole §9.5a listener set AND the §9.9b rule-2 whitelist, as the
  plan hoped. (b) A C++ `setProperty` on an input-owned property does NOT
  break a `value: page.draft` binding — the §9.1a "binding-preserving apply"
  residual needed nothing.
- **§9.1a mechanisms 1–3 and §9.9b rules 1–6 all in, tested by a hostile raw
  client.** Owned props carry a per-property epoch on every server-originated
  change (an echo is never sent, so every incoming value is deliberate and
  wins even on a focused input); a client `set` with an older epoch is
  dropped. Rule 6 = token bucket (100/s, burst 200) + close 1008 after 20
  refusals.
- **Host** (`app/qorejs/serve-web-host.js`): one `Session` per WebSocket, the
  socket as the Page's initial `channel`, principal from the slice-2 session
  cookie (`ws.requestHeaders()`), login routes shared with `--serve-state`
  (`installWebLogin` moved into `remote-shared.js`), shell from qrc at `/`,
  assets ONLY from `--web-root` (the document is never served).
- **Browser** (`lib/web/wui.js` + `lib/web/wui/index.html`): the patcher —
  the §9.4a routes (`text` = leading text node, `visible` = inline
  `display:none`, `attrs`/`css` client-side map diffs, attr-vs-prop), owned
  write-back (text debounced 150 ms, checkbox/select immediate, flushed before
  any event from the same node), handler-implies-preventDefault for
  click/submit/key-filtered keydown, veil + login.
- **Tests** (§11.4 tier 1 as planned, but stronger): `wui.js` itself runs in
  qorejs against a ~60-line fake DOM — `tests/tui/test-wui-rung1.sh` +
  `wui-dom-check.js` (dom / hostile / login / render), plus
  `QOREJS_WEB_SMOKE=1` headless Chrome (then retried `--dump-dom`; since §11.8
  driven over CDP). Docs: `docs/wui/README.md`.

### 11.7 Rung 1, slice 2 — LANDED 2026-10-02: keyed `Repeater` + TodoMVC

§6.5 built as decided, item by item. 1: `model` is a JS array (or any
sequence) or a count, with no `ListModel`. 2: `keyField` is a string. 3:
without it, rows are keyed by position. 4: a duplicate key is warned once
and the last row wins. 5: whole-entry reassignment. 6: the simple walk. 7:
same-parent `mv`, no new frame. 8: `index` is exposed. 9: the reconciler is
a pure header, `lib/wui/wui-reconcile.h` (old keys + new keys → `source`
per new row + `dropped`; moves are implied, and the sync core's child walk
emits them).

- **`WuiRepeater`** (`Repeater`) is a `QObject`, not an element. The browser
  never sees it. An element's `data` now keeps SLOTS (declared elements and
  Repeaters, in order), and `childElements()` is the expansion. So
  `Ul { Li{} Repeater{} Li{} }` puts the delegates between the two `Li`, and
  one model change is ONE `childElementsChanged`. The sync core turns that
  into rm/ins/mv frames.
- **Identity is cheaper than the plan assumed.** `model` is a `QJSValue`
  property, not a `QVariant`. A `QVariant` property would turn a JS array into
  a `QVariantList` and lose object identity. With `QJSValue`, `strictlyEquals`
  tells which entries are the SAME object, and the `map`-returns-the-others
  idiom leaves those rows completely untouched. Their bindings do not even
  re-run. Measured (`wui-dom-check.js list`): toggling one row costs exactly
  one `prop` frame, a reverse of three rows costs 2 `mv`, and an append costs
  the new row's `ins` frames.
- **The sync core dedups by value.** Each node keeps the last value it sent
  per property, and a NOTIFY that changes nothing on the wire is dropped.
  This covers a row binding that re-ran, and a QML `var` property, which
  notifies on every assignment. This is §6.5.5's "equality guards keep the
  wire quiet", enforced once in the core instead of trusted to every setter.
  A client write updates the cache too, so a later server write back to the
  OLD value is still sent.
- **Delegates are `deleteLater`'d.** A row is usually removed from inside its
  own handler (`onClicked: page.remove(modelData.id)`), and deleting an object
  mid-emission crashes. Delegates are CppOwnership, so a QML `destroy()` is
  refused, as with QtQuick's Repeater.
- **`focus()` became built-in.** §9.8a filed "focus this input" under
  post-v1 hooks. TodoMVC cannot be built without it: the edit field must take
  focus on double-click. So `Element.focus()` (a `Q_INVOKABLE`) sends a new
  down frame `{t:"focus",id}`. A call made before the element reaches the
  browser (from `Component.onCompleted`, or before the first dump) is held on
  the element and sent right after its `ins`. The other imperative calls
  (scroll, select) stay hook territory. Input also gained `escapePressed(value)`
  (keydown Escape, the `enterPressed` pattern) for TodoMVC's cancel.
- **The event-payload rule has an exception, now written down.** The patcher
  flushes a node's pending writes before relaying any event from that node. So
  a handler on the input itself may read `value`, and payload-less
  `onBlurred: commit(edit.value)` is correct. §9.1a rule 3 still holds across
  nodes.
- **TodoMVC** (`examples/wui/todo.qml` + `web/todo.css`, using TodoMVC class
  names) is the acceptance test. `wui-dom-check.js todo` double-clicks a row,
  half-types an edit, and then toggles one row and removes another. The
  editing row must keep its `<li>`, its `<input>`, the typed value and focus.
  It then commits with Enter, cancels with Escape, commits on blur, and runs
  filters, clear completed, toggle-all, and a blank rename (which removes the
  todo). Two of the spec's features are deviations, deliberately: filters are
  state, not URL routes, until `Router` lands; and todos are per-instance, not
  localStorage. The footer count is `Strong` + `Span`, which avoids `markup`,
  so §9.2 is still open.

### 11.8 Rung 1, slice 3 — LANDED 2026-10-02: routing, viewport, resume, broadcast, html

Everything §11.7 left for this slice. One restructuring made three of the five
features small.

- **The registry belongs to the document, and a channel is a PEER.**
  `WuiSync` used to be created per channel and to die with it. Now it lives
  as long as the Page. It holds the node ids, the last-sent value of every
  property and the §9.1a epochs. Channels are peers attached to it. A
  joining peer is dumped the registry; every later change is fanned out to
  the live peers. With no peer attached, the registry keeps tracking, so
  epochs still bump. Three of this slice's features follow from that shape:
  - **resume** is `attach()` of a new socket to the same Page. The re-dump
    carries the same ids and the current epochs (`ins.epochs`).
  - **broadcast** is N peers on one Page.
  - **a server write during an outage** still bumps its epoch, which is
    exactly what §9.13a item 4 needs: the draft recovered client-side loses
    to a server write the tab never saw.

  The state seam's §10.5a lessons carried over as planned. The NOTIFY
  connections belong to the document and are not made per peer.
  Provenance is per peer: the writer is not echoed, every other peer gets
  the value *without* an epoch, because one viewer's typing is not a server
  write. `closed`/destroyed/violation all funnel into one idempotent
  `dropPeer`. Rate limits and violation counts are per peer. One ordering
  bug surfaced on the way: a policy close must go on the wire BEFORE the page
  reports the drop. The host ends the session on that report and would
  otherwise close the socket with 1000 first.
- **The `env` handshake.** When a Page has a Router or a Viewport, a joining
  peer gets `{t:"env",route,media}` before the dump. It answers
  `{t:"env",loc,bp}` (2 s timeout, then defaults). Both apply BEFORE the
  dump, so a deep link in a narrow window paints the right route and layout
  the first time. The test asserts that no `prop`/`ins` frame follows
  `ready`. The cost is one round trip, and only for pages that use either
  element. Later changes are `{t:"loc",href}` (popstate, hashchange, an
  intercepted path-mode link) and `{t:"bp",index}` (on a crossing only).
  Both are validated as rule-5 payloads. Server-initiated navigation is
  `{t:"nav",href,replace}` / `{t:"back"}`. `pushState` fires nothing, so
  there is no echo to suppress.
- **`Router`** is a plain instance, `Router { mode: Router.Hash|Router.Path }`
  (hash by default), with `path`/`query`/`href`, `navigate`/`replace`/`back`
  and `match(pattern)` (`:name` captures, a final `*`). **`Route`** is a
  slot, like `Repeater`. A shared base class, `WuiSlot`, was extracted: the
  delegate instantiation, the host wiring and the deferred retirement. A
  Route instantiates its delegate only while its pattern matches, and keeps
  it across a params change. In path mode the patcher turns plain same-origin
  links into history entries. `HttpServer.serveStatic(dir, prefix,
  fallback)` gained a single-page-app fallback: a navigation (`Accept:
  text/html`) to a path with no file gets the shell, and a missing asset
  still 404s.
- **`Viewport` is an instance, not the §5.3 singleton.** A per-engine
  singleton cannot tell which Page it belongs to, and the named enums of the
  sketch (`Viewport.Narrow`) would freeze the breakpoint set. Breakpoints are
  the app's: `breakpoints: [{name, media}]` plus `fallback` (defaults:
  narrow < 600, medium < 1024, wide). The patcher runs `matchMedia` and
  reports only the index of the first match, once per crossing. The test
  asserts one frame across three resize steps.
- **Resume (§9.13a items 2–4).** The host's first frame is
  `{t:"session",id,resumed}`. The tab keeps the id in `sessionStorage` and
  reconnects with `?resume=<id>`. The same principal within
  `QOREJS_WEB_GRACE` (30 s) re-attaches. A session that still LOOKS attached
  is ambiguous. It may be a wifi blip: the old socket is dead, but TCP has
  not told the server yet. Or it may be a duplicated tab, which copies
  `sessionStorage`, id included. The host pings the old socket for 1 s. A pong
  means a live duplicate, which gets a fresh instance. Silence means a dead
  socket: the newcomer takes over, and the old socket is closed with 4002,
  which the patcher treats as stop ("replaced", no reconnect), so two tabs
  cannot ping-pong a session. Tested for real by SIGSTOPping a connected
  client. Form recovery runs only on a
  resumed session, since ids from a different instance mean nothing.
  Before `reset` the patcher snapshots every input-owned value that differs
  from what the server last sent, with its epoch, plus focus and caret.
  After `ready` it re-applies the snapshot wherever the re-dumped epoch is
  not higher, and sends the drafts as ordinary `set`s.
- **Broadcast (§9.6a)** is `--serve-web --broadcast`: one Session loaded with
  `broadcast: true`, where every socket is `attach()`ed. `Page.viewers`
  counts the browsers. `principal` is empty, because there is no single
  viewer to name. Sharing the route, but not the viewport, is deliberate.
  A newcomer follows the document's route (`nav` replace after its dump),
  and any viewer's navigation moves everyone. A shared document has no one
  window to follow, so `Viewport` stays at `fallback` (warned once).
  Per the test rule, the broadcast test asserts only peer-local
  invariants.
- **§9.2 decided: sanitized `html`.** It is a band-1 string property. The
  patcher builds it with its own allow-list tokenizer and `createElement`,
  never `innerHTML`, so the safety property holds by construction. That
  also makes it testable in the fake DOM; the Chrome smoke checks the same
  string in a real browser.
  - **Allowed:** inline tags, `class/title/lang/dir`, and `a href` limited to
    http(s), mailto, tel and relative targets.
  - **Removed:** `script`/`style`/… are dropped with their content; other
    unknown tags keep their text.
  - **Placement:** it is rendered between the leading `text` and the
    children. An update replaces only its own nodes.
  - **Escaping:** `escapeHtml()` on every element covers data interpolation.

  TodoMVC's footer count is now `html: "<strong>" + n + "</strong> items
  left"`, and its filters are plain `#/active` links read by a `Router`. The
  back button works with no navigation code in the app.

**The dashboard example** (`examples/wui/dashboard.qml`) found three defects
the fixtures had not:
- Relative stylesheets broke on every path-mode deep link (`/proc/1` asked for
  `/proc/dashboard.css`). The shell now sets `<base href="/">`.
- `Router.match()` returned `undefined` on a miss: an invalid `QVariant`
  reaches JS as undefined, not null. It now returns null, and Route uses an
  internal bool matcher.
- It suggested `--broadcast` while relying on `Viewport` for its phone
  layout, which broadcast cannot have. The sidebar-to-tab-bar change moved to
  an `@media` rule, which is the plan's own rule (§5.3: restyling is CSS), and
  `Viewport` keeps only real tree changes.

The Chrome smoke also turned out to be quietly flaky. `--dump-dom
--virtual-time-budget` does not wait for WebSocket traffic, so a page that
renders after a round trip is snapshotted empty. The retry loop hid this
until the env handshake made it common. The smoke now drives Chrome over CDP
(`tests/tui/chrome-cdp.js`, in qorejs; shell side `chrome-cdp.sh`, sourced by
both rung tests — rung 0's smoke moved too) and waits for a page-specific
readiness expression (default: the shell's `open` status).

Tests: `wui-dom-check.js` gained a fake window (location, history,
matchMedia, sessionStorage), and modes `route`/`path`, `resume`, `grace` and
`broadcast`, plus `dashboard` for the example. `dom` checks the sanitizer, `todo` follows hash links and the
back button, and the Chrome smoke adds a path-mode deep link and the
sanitized markup. `test-http-server.js` covers the SPA fallback.

### 11.9 Rung 2, slice 1 — LANDED 2026-10-03: client hooks (§9.8a)

As §9.8a sketched, with three additions the sketch did not have:

- **`Page.scripts`** — where `hooks.js` comes from. The shell is the
  framework's (qrc), so an app cannot add a `<script>` to it. The patcher
  appends each listed script once and never removes one: a script cannot be
  unloaded.
- **`Element.push(name, data)` → `received(name, data)`** — the
  document → hook imperative channel (LiveView's `push_event`). It is an
  event, not state: it is broadcast to the peers live at that moment, and is
  dropped with nobody watching, which includes everything pushed while the
  document was built (`start()` flushes the queue before any peer exists).
  A push from an element not yet registered is held until its `ins`, like
  `focus()`. State the hook needs is a property (`attrs: {"data-points":
  …}`), read in `mounted()`/`updated()`, so a reconnect redraws correctly.
- **A late `Wui.hook()`** — the node waits with no instance and is mounted
  on registration, so script load order never matters.

Rule 7 turned out to need a definition of "declared signals on the hook's
element". The rule: a hook may fire a signal declared **above every C++ level** of
the element's class chain (`WuiElement`/`WuiPage`), so `childElementsChanged`
or Page's `refused` are out. It must not be a schema event (those carry
typed, extracted arguments), nor any property's NOTIFY (a QML `property`
declares one), and it takes zero arguments or one `var`. As for every event,
it also needs a handler. The payload crosses as `QVariant`, so an object's
key order is lost (`QVariantMap` sorts) — documented, not engineered around.

`mounted`/`updated` are batched on the next animation frame
(`setTimeout(0)` without one) and held during a dump until `ready`, so a
hook sees its node WITH its children and one `updated` covers a burst of
frames. `received` runs immediately, unless a mount or update is pending,
in which case it runs after that. Hook exceptions are caught and logged so
one bad hook cannot stop the patcher.

`hook`'s schema route went from `none` to `hook` (the reservation became a
wire property); no codegen change, since it is a base prop.

Tests: `fixtures/wui-hooks.qml` + `wui-dom-check.js hooks` (lifecycle order,
emit, an update from a prop and from a child, push, a late registration,
destroy + emit refused after, a new delegate's early push arriving after its
mount) and `hooks-hostile` (raw frames: unhooked node, schema event, NOTIFY,
C++ signal, two-arg, typed-arg, unhandled, unknown — then the good one, then
rule 6). Chrome smoke: `examples/wui/hooks.qml` — an overflowing log stays at
the bottom, a canvas click returns as `picked`.

### 11.10 Rung 2, slice 2 — LANDED 2026-10-03: adopt-and-patch resume (§9.13a)

The half of §9.13a's "one combined feature" that reconnect needs, built
first and on its own: SSR first paint will be a second caller of the same
adopt path, fed from serialized HTML instead of a live DOM. **Browser-only**,
with no server or wire change: a resumed re-dump already carries the same ids
(and §11.8 put the epochs in `ins`), so it can be matched against the DOM.

On a resumed session's `reset` the patcher **pools** its nodes instead of
discarding them. Each `ins` whose id AND tag match a pooled node takes it
back, with its element, listeners, text node, pending-write bookkeeping and
hook instance. Only props whose value differs are applied. A prop absent from
the `ins` is at its default (the server omits defaults), so it is compared
against `defaultOf(spec)`, which is how a value reset while away is caught. Listeners are
diffed (they are kept per name now, so `removeEventListener` works), and the
owned-value wiring runs once per element. `ready` **sweeps** whatever is still
pooled: the node is gone from the document, its hook is destroyed and its
element removed.

Placement is the subtle part. Moving a DOM node blurs it, so an adopted element
is left where it is when the sibling before it among the parent's CURRENT
children (`_prevKid`: skipping text, `html` markup and unswept stale nodes)
is the one it should follow. Otherwise it is inserted right after that
sibling (or before the parent's first child when it is the first child), and
stale siblings in between do not matter. A change while away is therefore
one in-place patch, and only rows that really moved are moved.

Drafts keep the §9.1a rules. If an owned property's DOM value differs from
what the browser last had from the server, and the re-dump's epoch is not
newer, the DOM is left alone: the draft stays, focused, caret and all. The
existing `_snapshot`/`_recover` still runs and re-sends it as a `set` (for an
adopted element, re-assigning the same value is a no-op). A newer epoch
overwrites it. `_recover` is still the whole story for a reload, which has no
DOM to adopt. A dump cut short by another drop is merged back
into the pool (`_unpool`) before the next `reset`.

Hooks fall out: an adopted node keeps its instance, so a reconnect is no
longer `destroyed`+`mounted` but at most one `updated`.

The shell exposes its app as `window.wui` (for the console, and for the CDP
smoke, which forces a drop with `wui._ws.close()`).

Tests: `wui-dom-check.js resume` now asserts the opposite of before: the
input is the SAME element, never blurred, with listeners not doubled, and the
hook not remounted. A subtree changed while away (`fixtures/wui-app.qml`'s
`swap`: a keyed row swapped, two rows reordered, a sibling's text patched and
its `classes` reset to the default) is patched in place. Chrome smoke:
TodoMVC's focused half-typed field survives a dropped socket as the same
element with the caret where it was, and `hooks.qml`'s log keeps a reader's
scroll position and its hooked nodes. With adoption switched off, the resume
test fails.

### 11.11 Rung 2, slice 3 — LANDED 2026-10-04: server-side first paint (§9.13b)

As §9.13b decided. Pieces:

- **`Page.render(href, breakpoint)`** → `WuiSync::render()`: starts the
  registry if the first dump has not run, then serializes it — element,
  `text`, sanitized `html`, children; `data-wid` on each; attributes from the
  same `ins` props the patcher would apply (`propsOf(n, true)`, so no
  default is ever written), mirroring the routes (`class`, `css`+`visible`
  as `style` in CSSOM's own serialization `prop: v;` — Chrome keeps an
  authored `style` attribute verbatim, so a different form would show up as
  a DOM difference — `attrs`, `attr`, `prop` as attribute; textarea value as
  content; select value left to hydration). `lib/wui/wui-html.*` holds the
  escaping and a C++ port of the patcher's `html` allow-list, which
  re-serializes from tokens (text decoded, then escaped), so no input reaches
  the browser as markup unless the allow-list rebuilt it. The state JSON has
  every `<` as `\u003c`, so a `</script>` in a string cannot end its element.
- **`HttpServer.serveStatic(dir, prefix, fn)`**: the SPA fallback may be a
  function answering like a route (sync or Promise; the missing-handler's
  responder is moved into the continuation) — how deep links reach the render.
  `QNetworkReply` gained `rawHeader`/`hasRawHeader` (for the test's
  Set-Cookie check).
- **Host** (`serve-web-host.js`): `page(req)` for `/` and the fallback;
  `createEntry` shared by sockets and page requests; reload by cookie;
  `shared.trustedHost` (remote-shared.js) for the rebinding rule; `--no-ssr`.
  Responses are `no-store` (they carry a session id).
- **Patcher**: `boot` option (the shell parses `#wui-boot`, then removes it);
  `_hydrate` (walk `data-wid`, seed `_links` from the server's `<link
  data-wui-sheet>`, replay frames with `_sheets` deferred to the end so no
  link is dropped and re-added mid-way); `_claim` takes an element's leading
  text node and treats every other non-element child as server markup;
  `data-wid`/`data-wui-sheet` are removed, so the DOM equals a client build.
  `app.hydrated` until the first `ready` (or a failure); the shell keeps the
  veil off meanwhile, unless connecting takes over 3 s.

Three findings: (a) the markup insertion point during hydration — `_html`
inserts before the first REGISTERED child, and at a parent's hydration no
child is registered yet, so the markup went after the server's children; it
now looks for the first stamped child. (b) `pagehide` is too late for a
reload cookie in Chrome (the request is already sent), hence `beforeunload`.
(c) a test that compares child-node counts across parsed and built markup is
wrong by construction: parsing merges adjacent text nodes, building does not.

Tests: `wui-dom-check.js ssr` (page HTML incl. sanitized `html` and head
sheets; hydration keeps every element, text node count, markup, listeners,
links; resume + adopt; an early draft; reload-resume and the spent cookie; a
fresh load; the rebinding refusal), `ssr-path` (deep link + remembered
breakpoint; a wider window patched in place), `ssr-broadcast`; runner §11:
`--no-ssr`, login host without / with cookie / foreign Origin. Chrome smoke:
the fixture hydrates (no stamps left, first connect resumed in a fresh
profile), then a click and a real reload render the same session.
`test-http-server.js`: function fallback, sync and Promise.

**SSR budget (2026-10-04).** A page request cost an engine whoever asked,
and an unclaimed one held it for max(grace, 10) s — a crawler or a `curl`
loop could fill `QOREJS_MAX_SESSIONS` and leave real tabs the empty shell (or
none, at the cap). Now:

- **Only a navigation renders.** `GET` with `Sec-Fetch-Mode: navigate` where
  the browser sends it, else an `Accept` naming `text/html` (curl's `*/*`
  does not); never a prefetch (`Sec-Purpose`/`Purpose`). Anything else gets
  the empty shell, which costs an engine only if its script connects.
- **Unclaimed renders are capped:** 4 per peer address
  (`req.remoteAddress`, new on HttpServer requests) and half of
  `QOREJS_MAX_SESSIONS` in all, so sockets always keep room. A render leaves
  the budget when its socket attaches. Over budget: the empty shell.
- **Pickup is a fixed 10 s**, no longer tied to the grace period.

A spoofed `Accept` still renders, within the per-peer cap: the budget bounds
what one peer can hold, not what it can request. Many peers can still use
half the engines. That bound is deliberate, and `--no-ssr` remains the switch.
Runner §11b: curl, fetch, prefetch and HEAD are not rendered; the per-peer
cap (another peer still renders); the overall cap; a claim (`wui-dom-check.js
claim`) frees a slot; sockets still connect at the cap.

**Hash routes under SSR (2026-10-04).** The twin of the breakpoint cookie:
the tab leaves its href in `wui_loc_<port>` (a year, written on the `env`
reply, every location relay and every document-driven `nav`), and a page
request renders a hash-mode Router from it — `Page.render(href, bp, loc)`,
where `loc` is applied to the Router and the result carries `loc` (the
route's href) in the boot JSON. The patcher compares `boot.loc` with the
address bar: a mismatch means the render is a stale guess, so `hydrated`
stays false (the veil holds) until `env` corrects the route. The cookie is
per origin, not per tab — another tab's hash is the guess, never the truth.
Tests: `wui-dom-check.js ssr-hash` (`fixtures/wui-route-hash.qml`).

### 11.12 The "real app" slices — LANDED 2026-10-05: Dialog + per-viewer nav

The parked rows §9.15 and §9.18 said "wait for a real app"; the dashboard IS
that app (`plans/robust-zooming-origami` execution, four slices).

- **§9.15a Dialog + `showModal()`/`close()`** (slices 1–2): the schema element
  `<dialog>` with `closed`/`cancelled`, the `Element.showModal()`/`close()`
  built-ins with focus()'s whole mechanics (down frame `{t:"modal",id,show}`,
  held until `ins`, acting-peer-else-holders). No `open` prop — modality is a
  per-viewer action. The dashboard's `/proc/:pid` kill confirm uses it: the
  modal opens on the clicking viewer, the shared `killPid` lock is everyone's,
  `doKill()` guards pid 1 and the dashboard itself. The overview's chart card
  reuses the `"chart"` hook (`web/dashboard.js`), samples as `data-points`
  state.
- **§9.18a `Router { perViewer: true }`** (slices 3–4): union registry +
  projected streams (§9.18a above for the design). On the dashboard: the nav
  tab bar's `on` marker cannot be a server binding under perViewer (the
  address bar is not document state), so the `"nav"` hook marks it
  client-side — client-side presentation of client-side state, no property
  writes.
- Chrome smokes (`QOREJS_WEB_SMOKE=1`): the kill dialog opens/closes as a
  real `<dialog>` on `/proc/1` under `--broadcast`, the chart picks a click,
  and a tab keeps its own route across a reload (the two-tab simultaneity is
  pinned by `peerroute` fake-DOM — one Chrome per `cdp_dom`).

### 11.13 §9.14 remainder — LANDED 2026-10-05: Element.scripts + on-disk module web/

- **`Element.scripts`** — the twin of `Element.styles` for hooks: any element
  names the client scripts it needs; each src loads once when first named and
  is NEVER removed (a script cannot be unloaded), so no bookkeeping beyond
  the patcher's `_scripts` src set — unlike `styles`, nothing is reconciled
  or dropped. Schema base prop + `WuiElement` property + patcher route
  `scripts`. How a component ships its own hooks:
  `Div { scripts: ["_qore/mod/CliWeb/cli-hooks.js"] }`. Regression:
  `wui-dom-check.js hooks` (loaded once across two naming elements, kept
  after the naming element leaves).
- **On-disk module `web/` folders** — `--serve-web` walks the engine's QML
  import paths (new `importPaths()` global, `import-path.cpp` — the read
  twin of `addImportPath`), not just qrc `:/qt/qml`, and mounts every module
  directory with a `web/` folder at `/_qore/mod/<URI>/`. Covers the
  build tree (`<build>/qml`), the installed reldir, and `QML_IMPORT_PATH`
  entries. A URI found on both keeps its qrc copy (installed wins). Whether
  the document imports the module was never a condition — the walk mounts
  every module folder it finds; the README now says so. Regression:
  `test-wui-cliweb.sh` 1b (a `DiskMod` under `QML_IMPORT_PATH`).

## 12. Related

- `plans/tui-remote.md` — §2.4 (the asymptote this plan takes seriously),
  §9 (the scene seam WUI reuses), §10.7/10.17 (shared open questions on
  write authority; §10.18 echo reconciliation is decided by §9.1a), §6.3 (whose
  proxy design §9.12 mirrors with reversed home).
- `plans/tui-terminal-abstraction.md` — orthogonal (rendering ladder for
  terminals); WUI shares nothing below the sync layer.
- `plans/done/interactive-hosting.md` item C — per-connection engine/session
  infrastructure, shared with §9.6 (landed as the `Session` global).
- `plans/remote-authz.md` — principals, roles, `_acl`, per-principal
  documents; the identity layer §9.9a reuses (§11.1/§9.9a gap 2).
- `app/qorejs/serve-host.js` / `serve-state-host.js` / `remote-shared.js` —
  the two landed hosts a `--serve-web` host is a sibling of (§11.2).
- TuiQml experiment — the widgets-as-QML-over-primitives precedent for
  Layer 2.
- Prior art: Phoenix LiveView / Blazor Server (option C's architecture),
  qmlweb (option B's cautionary tale), PureQML/qmlcore (B′'s existence
  proof — AOT QML-dialect→JS compiler, §3.2), Qt for WebAssembly +
  Canonical's QML-in-browser effort (option A family), TodoMVC (the
  comparison rig).


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **WUI — web apps in QML** — `plans/wui.md`: a third QML widget world
  (`import Wui`) targeting the browser DOM, as `Tui` targets the terminal.
  Reuse the language, not QtQuick: Layer-1 HTML-mirroring elements +
  `Repeater`/`Router`/`Viewport` (`Fetch` dropped 2026-10 — `Qore.Network`'s
  declarative `NetworkAccessManager` is the fetch story; `Viewport` relays a
  discrete `breakpoint`, never a continuous `width`). Chosen architecture: server-side
  qorejs document + WebSocket tree-sync + thin framework-free JS DOM patcher
  (LiveView/Blazor-Server model) — structurally tui-remote's rung-4 scene seam
  with a second vocabulary (no layout engine needed: Yoga ≡ CSS flexbox).
  TodoMVC sketch as vocabulary test (V4-probed — no object spread, quirk #37).
  **Designed, not implemented** (2026-07): most §9 questions decided — keyed
  Repeater reconciliation (reusing tui-remote's `NodeReparent` for reorder),
  attribute/event codegen table + enums, sessions (per-connection default +
  broadcast, main-thread engines over one shared tracker), auth (cookie at
  upgrade via the existing `addWebSocketUpgradeVerifier` + Origin check) +
  seven-rule inbound whitelist, reconnect (grace timeout + dumb re-dump +
  client-side form recovery), named client hooks (LiveView-style), naming
  (`Wui`, tag-verbatim elements, DOM-property attrs, Qt past-tense signals).
  Transport already exists (`Qore.HttpServer` ws/serveStatic/listenTls).
  **2026-10 refresh (§11):** the substrate it assumed "later" landed for the
  tui-remote seams — `Session`, the state seam's JSON `t:` frames, multi-client
  fan-out, per-peer authz, `setWebSocketAuth`. Consequences: (a) **the sync core
  is C++ inside the document's engine**, owned by `Page`, behind a duck-typed
  channel passed as an initial property (the screen seam's `ttyDevice` shape) —
  `Session` forbids the host from walking a per-connection graph, and the channel
  keeps `Wui` from linking `Qore.HttpServer`; host = a `--serve-web` sibling of
  `serve-host.js`; tree frames extend the `t:` vocabulary (`ins`/`rm`/`mv`).
  (b) **browser auth is still owed**: the shipped `installAuth` policy is an
  `Authorization: Bearer` header a browser cannot send on a WebSocket handshake —
  WUI needs a cookie policy through the same hook, plus the upgrade request
  exposed on the server-side socket wrapper (today it has only `send`) so the
  principal reaches `Session.load(url, {principal})`. (c) proposed **rung 0
  first**: a ~200-line browser client for the EXISTING `--serve-state`
  protocol + plain HTML — niche value now, and it burns down cookie auth, qrc
  serving and reconnect before any tree-sync exists. Also: a testing story
  (in-qorejs mirror client + env-gated headless-Chromium smoke), and the TodoMVC
  sketch fixed where it broke its own rules (`visible` name clash, no
  `keyField`, handler reading the server mirror instead of the payload).
  **Rung 0 slice 1 LANDED (2026-10-02)** — a browser on the state seam: the
  `--serve-state` port also answers HTTP. `/_qore/device-client.js`
  (`lib/web/`, a framework-free client: `state`/`watch`/`set`/`call`→Promise/
  `logFilter`, jittered reconnect, same-hash resume, stop on a changed interface
  or 4001) and `/_auto/` (a page generated from the `iface` frame) ship in qrc;
  `/` is `--web-root` > the document's `_webRoot` > the generated page, and a
  NAMED root that is missing/has no `index.html` fails startup. Two findings:
  (a) **every host now refuses a foreign `Origin`, zero-config included**
  (`installAuth`, both seams — CSWSH); the host's own page passes only when
  addressed by IP literal or `localhost`, since DNS rebinding forges a matching
  `Host` for a NAME; (b) `serveStatic` serves a `:/` root unchanged — no C++.
  Tests: `tests/tui/test-wui-rung0.sh` (+ `wui-client-check.js`, the library
  run in qorejs over a browser-WebSocket shim; `QOREJS_WEB_SMOKE=1` adds
  headless Chrome). **Slice 2 LANDED (2026-10-02) — browser login**:
  `/_qore/login` trades an existing deployment token for an `HttpOnly`/
  `SameSite=Strict` cookie `qore_session_<port>` (HMAC-SHA256 over principal +
  expiry + the principal's CURRENT token, key `QOREJS_WEB_SECRET` or random per
  process); `installAuth(server, warn, sessions)` takes the cookie only beside an
  acceptable Origin and 401s a cookie-less browser on any credentialed host; the
  authz host reads the principal off the new **`JsWebSocket.requestHeaders()`**
  (Qt keeps the handshake headers on the accepted socket — the hook/handler
  correlation needed nothing stashed) and skips `hello`. The client probes
  `/_qore/session` after a pre-frame failure (refused and down are the same 1006
  in a browser). Side findings: a route descriptor's `headers` used to REPLACE
  the header set, dropping `type`'s Content-Type (fixed); new
  `QMessageAuthenticationCode` global (HMAC). Tests: `test-wui-rung0.sh` §5,
  `test-qmessageauthenticationcode.js`, `test-httpserver-descriptor.js`.
  **Rung 1 slice 1 LANDED (2026-10-02) — `qorejs --serve-web` (§11.6):** the
  `Wui` plugin (`lib/wui/`, pure Core+Qml, `import Wui`): ONE C++ base
  `WuiElement` (= `Element`) + `Page` + the C++ sync core `WuiSync` (inside the
  session engine, over a duck-typed `channel`, §11.2); every other element is a
  GENERATED `.qml` file (`lib/wui/elements/`, `qorejs lib/wui/codegen.js` from
  `lib/wui/wui-schema.json` — the §9.4a table, also embedded for the whitelist
  and sent to the browser as the first frame). Host
  `app/qorejs/serve-web-host.js` (one `Session` per WebSocket, socket = the
  Page's initial `channel`, principal from the session cookie); browser
  patcher `lib/web/wui.js` + shell `lib/web/wui/index.html`. §9.1a mechanisms
  (provenance, epochs, payload values) and §9.9b rules 1–6 are in. Two findings:
  `isSignalConnected` sees QML `onX:` handlers (= the listener set AND the
  whitelist), and a C++ `setProperty` keeps a `value: page.draft` binding.
  Tests: `tests/tui/test-wui-rung1.sh` (the real `wui.js` against a fake DOM in
  qorejs, a hostile raw client, login, Chrome smoke). Docs: `docs/wui/`.
  **Rung 1 slice 2 LANDED (2026-10-02) — keyed `Repeater` + TodoMVC (§11.7):**
  `WuiRepeater` (`Repeater`, a QObject, not a node) over a pure reconciler
  (`lib/wui/wui-reconcile.h`); an element's `data` keeps SLOTS (elements +
  Repeaters, in order) and `childElements()` is their expansion, so delegates
  sit between static siblings and one model change is one child-list diff.
  Four findings worth keeping. (a) **`model` is a `QJSValue` property** — a
  `QVariant` one would turn the JS array into a `QVariantList` and lose object
  identity; with it, `strictlyEquals` skips untouched entries entirely (the
  `map`-returns-the-others idiom ⇒ a toggle costs ONE `prop` frame). (b) The
  sync core now **dedups by value** per node/prop (a re-run row binding or a
  QML `var` property notifies without changing anything); a client write
  updates the cache too. (c) Delegates are `deleteLater`'d (a row is removed
  from inside its own handler) and CppOwnership (QML `destroy()` refused, as in
  QtQuick). (d) **`Element.focus()` is built in** (down frame `{t:"focus",id}`,
  held until the element's `ins` when called early) — TodoMVC's edit field
  cannot exist without it; other imperative calls stay §9.8a hooks.
  `Input.escapePressed(value)` added. The §6.5 acceptance test is
  `wui-dom-check.js todo` against `examples/wui/todo.qml`: a half-typed edit
  survives other rows' toggle/remove (node, value, focus).
  **Rung 1 slice 3 LANDED (2026-10-02) — routing, viewport, resume, broadcast,
  `html` (§11.8); rung 1 is complete.** The restructuring that carried it:
  **`WuiSync` is the DOCUMENT's (created with the Page, lives as long), and a
  channel is a PEER** — the registry (ids, last-sent values, epochs) keeps
  tracking with no peer attached, a joining peer is dumped it, changes fan out.
  So resume = `Page.attach(newSocket)` (same ids, `ins.epochs` ⇒ the browser's
  recovered draft loses to a server write it missed), broadcast = N peers
  (`--broadcast`, `Page.viewers`; provenance per peer, the others get the write
  WITHOUT an epoch), and one idempotent `dropPeer`. A policy close must hit the
  wire BEFORE the page reports the drop (the host's teardown would close with
  1000 first). `{t:"env"}` handshake before the dump when a Router/Viewport
  exists, so a deep link in a narrow window paints right the first time.
  `Router` (hash default / `Router.Path` with link interception + the new
  `serveStatic` SPA fallback) and `Route` (lazy slot; shares the new `WuiSlot`
  base with `Repeater`); `Viewport` is an INSTANCE with app-named breakpoints
  (`matchMedia` in the browser, one frame per crossing), not §5.3's singleton.
  Host: `{t:"session",id,resumed}` → `sessionStorage` → `?resume=` within
  `QOREJS_WEB_GRACE` (30 s) for the same principal; a session that still looks
  attached is PINGED (pong ⇒ a live duplicated tab ⇒ fresh instance; silence ⇒
  a blip the server missed ⇒ takeover, old socket closed 4002 ⇒ that tab stops,
  no ping-pong — tested by SIGSTOPping a client); violations end the session
  without grace. §9.2 decided: sanitized **`html`** (band 1) built by an
  allow-list tokenizer with `createElement`, never `innerHTML`, plus
  `escapeHtml()`. Tests: `wui-dom-check.js` fake window + `route`/`path`/
  `resume`/`grace`/`broadcast` modes; Chrome smoke adds a path-mode deep link.
  Example: `examples/wui/dashboard.qml` (live `/proc`, path routes, deep links,
  Viewport, a `--broadcast` notice board), whose first real-browser look found
  two defects: relative stylesheets broke on deep links (fixed: `<base
  href="/">` in the shell) and `Router.match()` returned `undefined` (an invalid
  `QVariant` is undefined in JS, not null). **Chrome smoke runs over CDP now**
  (`tests/tui/chrome-cdp.js`): `--dump-dom --virtual-time-budget` does not wait
  for WebSocket traffic, so it snapshotted round-trip pages empty — a flake the
  old retry loop hid.
  **Rung 2 slice 1 LANDED (2026-10-03) — client hooks (§9.8a → §11.9):**
  `Element { hook: "name" }` + `Page.scripts: ["hooks.js"]`, where
  `Wui.hook(name, {mounted, updated, destroyed, received})` registers a
  per-node template (`Object.create`, `this.el`, `this.emit`). Document → hook:
  state via props (`attrs`), events via `Element.push(name, data)` (`{t:"push"}`,
  broadcast to live peers, dropped with nobody watching — incl. everything
  pushed while the document was built). Hook → document: `this.emit(sig,
  data)` (`{t:"hook"}`), rule 7: a signal declared above every C++ level of
  the element's class, not a schema event, not a NOTIFY, handled, ≤1 `var`
  arg. Object payloads lose key order (`QVariantMap`). `mounted`/`updated`
  batch per animation frame, held until `ready` during a dump; a late
  `Wui.hook()` mounts waiting nodes. Example: `examples/wui/hooks.qml`
  (log tail, canvas chart, clipboard). Tests: `wui-dom-check.js
  hooks`/`hooks-hostile`, Chrome smoke.
  **Rung 2 slice 2 LANDED (2026-10-03) — adopt-and-patch resume (§9.13a →
  §11.10), browser-only:** a resumed re-dump (same ids) is matched to the kept
  DOM by id+tag instead of rebuilding — only differing props applied (absent =
  default, `defaultOf(spec)`), listeners diffed, an in-place element never
  moved (moving blurs), unclaimed nodes swept at `ready`. Focus, caret,
  drafts, scroll and mounted hooks survive a reconnect; a newer epoch still
  wins over a draft; `_snapshot`/`_recover` remains for reloads. Shell exposes
  `window.wui`. Tests: `resume` mode (same element, no blur, swap/reorder/
  default-reset patched), Chrome smoke (TodoMVC focused draft, hooks log scroll).
  **Module-provided stylesheets LANDED (2026-10-03, wui.md §9.14):** any
  element takes `styles: [urls]`; the patcher merges every live element's
  `styles` into `<head>` before `Page.stylesheets` (app rules win), dropping a
  sheet with its last element and reconciling `<link>`s by href (no unstyled
  flash, resume keeps them). `--serve-web` mounts the `web/` folder of every
  module its startup compile loaded at `/_qore/mod/<URI path>/`
  (`qt_add_qml_module(... RESOURCES web/x.css)` → qrc `:/qt/qml/<URI>/web/`) —
  that folder only, never the module's QML. So a Wui component library ships
  its look with its markup. Tests: `wui-dom-check.js dom` (order, dedup,
  removal, identity of an unchanged link), `resume` (sheets survive adopt),
  `test-wui-cliweb.sh` (served / not-served URLs, CliView's sheet in `<head>`).
  **Server-side first paint LANDED (2026-10-04, wui.md §9.13b → §11.11):** the
  page request renders the tab's Session (`Page.render` → HTML with
  `data-wid` + the dump as `#wui-boot` JSON), the patcher hydrates it in place,
  the socket resumes it (adopt-and-patch reconciles the gap). Reload keeps the
  instance via a 10 s `wui_resume_<port>` cookie set on `beforeunload`;
  `wui_bp_<port>` remembers the breakpoint; path routes render, hash routes
  render from the remembered `wui_loc_<port>` (§11.11 "Hash routes") and are
  corrected by `env` when the guess was stale. Empty shell for `--no-ssr`,
  login-without-session, the session
  cap, and an untrusted Host (DNS rebinding — `shared.trustedHost`).
  `serveStatic` fallback may be a function.
  **Stall probe (2026-10-04):** thread-per-connection measured and parked —
  see §9.6a "Measured".
  **Dialog + per-viewer navigation LANDED (2026-10-05, wui.md §9.15a/§9.18a →
  §11.12):** the dashboard "real app" slices. `Dialog` + `showModal()`/`close()`
  (per-viewer modal, no `open` prop, acting-peer routing, held until `ins`) and
  `Router { perViewer: true }` under `--broadcast` (union route registry, each
  peer's stream a projection: holder-routed ins/rm/mv/prop/focus/modal/push,
  per-peer mv indexes, rm by had-it tracking, no nav rebroadcast, newcomer env
  loc picks its view, inbound view violation, SSR renders the request path's
  own projection). Dashboard: chart card, kill confirm, the client-side `"nav"`
  tab marker. Tests: `wui-dom-check.js dialog`/`peerroute`, dashboard mode
  extended, rung1 SSR deep-path greps, Chrome smokes (dialog, chart pick,
  per-viewer route across a reload).
