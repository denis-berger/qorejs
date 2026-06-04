# v0.7–v0.10 — TUI module

> **Status (v0.10):** all 15 milestones below are implemented and the full
> test suite passes. The TUI ships as a standalone, host-agnostic `Tui`
> QML module (milestone 14); `Tui.Popup`/modal overlays landed in v0.10
> (milestone 15). What remains is net-new scope — `Tree`, multi-select
> `List`, theming, image protocols — tracked in §7. This document is kept
> as the design record.

A working document for future-us. Goal: bring up a declarative terminal
UI module callable as `import Tui 1.0` from `.qml` scripts, with no
QtQuick dependency. This file studies how existing TUIs are built, which
of QML's mechanics carry over and which don't, and proposes an
architecture firm enough to start cutting code from — while flagging
the decisions that genuinely should wait for first contact.

---

## 1. Goal recap (from CLAUDE.md)

- C++ types registered via `qmlRegisterType<T>("Tui", 1, 0, "Foo")`:
  `Screen` (root, owns terminal in raw mode), layout types
  (`Hbox`, `Vbox`, `Stack`, `Grid`), widgets (`Label`, `Button`,
  `Input`, `List`, `Table`, `Progress`, `Spinner`).
- Backend writes ANSI escape sequences to stdout — no ncurses.
- Frame diffing for minimal updates; SIGWINCH for resize.
- Stdin in raw mode via `QSocketNotifier`; key parser; dispatch to
  focused element through signals.
- Property bindings work end-to-end: `Label { text: "n=" + counter }`
  re-renders when `counter` changes.
- Invocation: `qorejs ui.qml` with `import Tui 1.0` and a `Screen` root,
  or possibly `qorejs --tui ui.qml`.
- **Two root modes, both first-class** (added after design review):
  - **Fullscreen** (`Tui.Screen`) — alt-screen, owns the whole terminal,
    classic TUI (htop, vim shape).
  - **Inline interactive** (`Tui.InlineRegion`) — Claude-Code / `cargo`
    shape: stays on the primary screen, owns the bottom N rows, log
    lines scroll into the terminal's native scrollback above the live
    region, raw stdin still captures keys for the interactive band.
    Required, not optional — many of the scripts qorejs is meant for
    (long-running tasks with progress, REPLs, agents) are inline-shaped,
    not fullscreen.

That gives the *what*. This document is the *how*.

---

## 2. Why this is the hard one

The earlier wrappers (`QFile`, `QProcess`, etc.) are thin re-exposures
of code Qt already wrote. The TUI module is genuinely new code, with
several couplings that have to land at the same time:

- **Layout** — a non-trivial layout engine (or a deliberate decision to
  ship a small one). Anchors and `QtQuick.Layouts` belong to QtQuick;
  we cannot pull them in.
- **Render pipeline** — a screen buffer, a diff against the previous
  buffer, and an ANSI emitter. Per-cell, with style.
- **Reactive update loop** — property bindings already invalidate, but
  we need to coalesce many invalidations into one frame.
- **Input** — raw-mode stdin, a state-machine parser for escape
  sequences (arrows, function keys, mouse, focus events, bracketed
  paste), and a focus model.
- **Terminal lifecycle** — raw mode on/off, alt screen, cursor hide,
  resize, clean restore on any exit path including crashes and
  signals.

Get any one of these wrong and the whole thing feels broken. The good
news is each is well-trodden territory in other ecosystems; the work is
mostly translation, not invention.

---

## 3. Three reference frameworks

Picked for QML-adjacency: each one is declarative (or close to it),
each maps a tree of components/widgets to a terminal cell grid, each
has a well-documented render pipeline.

### 3.1 Textual (Python)

The closest ideological cousin. Widget tree, CSS for styling, reactive
attributes that re-render dependent widgets when changed. Async-first.

What's worth stealing:

- **Segment-based render**. A widget produces a list of `Segment(text,
  style)` rather than writing characters into a grid. The compositor
  combines segment lists down the tree, handles wide-character (CJK,
  emoji) width correctly, and only at the very end emits ANSI text.
  This is inherited from Rich and is the best answer I've seen to
  "the terminal is not a grid."
- **Symmetric-difference compositing**. Textual keeps a *render map*
  (region → segments) per frame, then symmetric-diffs against the
  previous frame to find the smallest set of regions that changed.
  Crucially, this catches cases like "a widget moved" that a naive
  per-cell diff handles correctly but expensively.
- **CSS layer is optional in spirit**. The TCSS dialect is a lot of
  surface area; we'd want something far smaller (or skip it: QML
  already has property assignment that does the same job).
- **Reactive attributes** map almost 1:1 onto QML's `Q_PROPERTY` +
  `NOTIFY` signal. Every `reactive()` in Textual is a Q_PROPERTY in
  our world — and we get the binding-expression parser from QML for
  free, which Textual had to invent.

What doesn't translate:

- The CSS engine. If we want themable styling we do it in QML
  (states, property bindings), not by re-implementing a CSS parser.
- The async/event-loop pattern (asyncio coroutines) — we have
  `signalToPromise` and Qt's event loop already.

### 3.2 ink (JavaScript / React)

React-renders to a virtual node tree, hands the tree to **Yoga** (the
Flexbox engine that powers React Native), Yoga computes box positions,
ink writes the result with diffing.

What's worth stealing:

- **Use a real layout engine**. Don't invent one. Yoga is C++,
  permissively licensed, single-header-ish, and battle-tested. A
  wrapper around Yoga is *much* less code than a hand-rolled flexbox,
  and the behaviour is predictable to anyone who's touched React
  Native or CSS flex. This is probably the single biggest force
  multiplier available to us.
- **Per-frame render-then-diff is fast enough**. ink (and Textual)
  both render the whole tree on any change and diff against the
  previous frame. This is CPU-cheap on terminal-sized grids
  (a 200×60 terminal is 12k cells; a full re-render is microseconds).
  Don't optimise the invalidation graph until profiling forces it.
- **Hooks → reactive properties**. We already have property bindings;
  the React equivalents (`useState`, `useEffect`) are not better,
  just different.

What doesn't translate:

- The component model. React function components wrap behaviour and
  state in one closure; QML splits them across Q_PROPERTY,
  Component.onCompleted, and signal handlers. Different shape, same
  expressive power.
- Yoga only does layout. We still need our own widget classes,
  rendering, focus, input.

### 3.3 Slint (declarative GUI, Rust+C++)

The most QML-adjacent in *language design*: Slint's `.slint` DSL is
visibly a QML descendant (property bindings, components, signals/
callbacks, states, transitions). Backends are pluggable — femtovg
(GL), Skia, software CPU.

What's worth stealing:

- **Existence proof.** A QML-shaped DSL with property bindings can
  describe non-trivial UIs without imperative goo. We already knew
  this from QtQuick, but Slint demonstrates the same model can drive
  a ground-up renderer that is much smaller and simpler than Qt
  Quick's scene graph.
- **Backend abstraction matters.** Slint separates "the item tree
  with bindings" from "the renderer that turns items into pixels".
  Our equivalent split is "Tui.Screen + Tui.* items" vs "the
  terminal-cell renderer". Even if we only ever ship one backend,
  the discipline of keeping the renderer decoupled pays off when
  testing (we can render to an in-memory buffer in tests with no PTY).

What doesn't translate:

- Slint does not (as of this writing) ship an official terminal
  backend. There is no shortcut here — we are building the renderer.

### 3.4 Widget catalogs compared

CLAUDE.md proposes a v0.7 catalog of `Screen`, `Hbox`, `Vbox`, `Stack`,
`Grid`, `Label`, `Button`, `Input`, `List`, `Table`, `Progress`,
`Spinner`. Before committing, here's what the established frameworks
actually ship — that tells us what users expect from a TUI toolkit
and which of our proposed items carry their weight.

| Category      | Textual                                                    | ink (core)         | Bubbles (Bubble Tea)              | Ratatui                          | qorejs proposal           |
| ------------- | ---------------------------------------------------------- | ------------------ | --------------------------------- | -------------------------------- | ------------------------ |
| **Root/app**  | `App` (implicit)                                           | `render(<App/>)`   | `tea.NewProgram`                  | `Frame` per draw                 | `Screen` ✓               |
| **Layout**    | `Horizontal`, `Vertical`, `Grid`, `Container`, scrollables | `Box` (flexbox), `Spacer` | none — user composes via lipgloss | `Layout` (constraint solver), `Block` | `Hbox`, `Vbox`, `Stack`, `Grid` |
| **Text**      | `Label`, `Static`, `Pretty`, `Digits`, `Markdown`, `Rule`, `Link` | `Text`, `Newline`, `Transform` | (in viewport)              | `Paragraph`, `Block`             | `Label` only             |
| **Buttons/toggles** | `Button`, `Switch`, `Checkbox`, `RadioButton`, `RadioSet` | none in core | none in core                     | none — compose by hand           | `Button`                 |
| **Text input** | `Input`, `MaskedInput`, `TextArea`                        | `ink-text-input` (3rd-party) | `textinput`, `textarea`        | none — 3rd-party                 | `Input`                  |
| **Selection** | `Select`, `OptionList`, `SelectionList`, `ListView`        | `ink-select-input` | `list`                            | `List` (with selection)          | `List`                   |
| **Tabular**   | `DataTable`                                                | none               | `table`                           | `Table`                          | `Table`                  |
| **Tree**      | `Tree`, `DirectoryTree`                                    | none               | none                              | 3rd-party                        | —                        |
| **Feedback**  | `ProgressBar`, `LoadingIndicator`, `Sparkline`             | 3rd-party          | `progress`, `spinner`, `paginator`, `stopwatch`, `timer` | `Gauge`, `LineGauge`, `Sparkline`, `Chart` | `Progress`, `Spinner` |
| **App shell** | `Header`, `Footer`, `Tabs`, `TabbedContent`, `ContentSwitcher`, `Collapsible` | none | none           | `Tabs`                           | —                        |
| **Output/log** | `Log`, `RichLog`                                          | `Static` (append-only) | none                          | none                             | —                        |
| **Scrolling** | `ScrollableContainer`, etc.                                | none               | `viewport`                        | scrollable widgets               | —                        |

The core set every framework agrees on is: **a root, vertical/horizontal
containers, a text element, a single-selection list, a button/keypress
target, a text input, a progress indicator**. Everything beyond that is
either niche (sparkline, markdown) or stacks on top of those primitives.

### 3.5 Evaluation of the proposed list

**Solid keepers** (universal across frameworks, cheap to build):
`Screen`, `Hbox`/`Vbox`, `Label`, `Button`, `Input`, `Progress`,
`Spinner`. Nothing controversial — every framework ships these or
expects users to roll equivalents trivially.

**Question marks**:

- **`Stack`** — name overloaded. Could mean (a) Z-stack/overlay
  (z-ordered children at the same rect, useful for modals), (b)
  one-of-N content switcher (Textual's `ContentSwitcher`, used with
  `Tabs`), or (c) push/pop screen stack (Textual's screen stack). All
  three are useful but they're three different things. CLAUDE.md
  doesn't specify. *Decide what `Stack` means before implementing —
  see §7.8.*
- **`Grid`** — Yoga is flexbox, not CSS Grid. A real grid (named
  tracks, grid-area) is a separate layout algorithm. We can offer a
  *simple* grid (N columns × M rows of equal cells) cheaply on top of
  Yoga; CSS-Grid-equivalent is a project on its own. Recommend: ship
  simple-grid in v0.7, document the limitation, defer real grid.
- **`List`** — Textual ships *four* list-shaped widgets (`ListView`,
  `OptionList`, `SelectionList`, `Select`) precisely because "list" is
  ambiguous: scrolling vs. paginated, single vs. multi-select, items
  as widgets vs. items as strings. Pick one for v0.7 — recommend
  single-select string list with keyboard navigation; defer
  multi-select and arbitrary-widget items.
- **`Table`** — by far the heaviest interactive widget here. DataTable
  in Textual is ~2k lines; Bubbles' table is meaningfully complex.
  Cell rendering, column widths, scrolling in two dimensions, header
  rows, selection model. *Recommend pulling Table out of v0.7 and
  giving it its own milestone (v0.7.1 or v0.7).* The starter set
  doesn't need it to be useful.

**Notable absences from the proposed list** that frameworks treat as
core:

- **A wrapping/paragraph text widget**. `Label` in Textual and Ratatui
  is single-line. Multi-line wrapped text is a separate widget
  (`Static` / `Paragraph`). For a logs/help/about pane, you need this
  on day one. Recommend: add `Text` (or make `Label` wrap-capable
  with a `wrap` property — QML idiomatic).
- **A scrollable container**. Every framework ships one
  (`ScrollableContainer`, `Viewport`). Without it, content larger
  than the screen is unusable. Recommend: add `ScrollView` or fold
  scrolling into a property on layout containers.
- **Border/frame as a first-class concept**. Ratatui's `Block` is
  *the* most-used widget — borders, titles, padding. In QML idiom
  this would more naturally be properties on every `TuiItem` (e.g.
  `border: true; borderTitle: "Files"`) rather than a separate
  widget. Decide where it lives.
- **Checkbox/Switch**. Cheap to build, high utility, present in
  Textual. Worth including.
- **Header/Footer convention**. Not a widget per se, but Textual's
  default app shell (header bar with title, footer bar with key
  hints) is what users expect a TUI to look like. Could be left to
  application code, but documenting the pattern in an example matters.

**Recommended revised v0.7 catalog** (12 types, swap-out shown vs.
original):

```
Screen                          (kept)
Hbox, Vbox                      (kept)
SimpleGrid                      (kept, scope-narrowed from "Grid")
ScrollView                      (added — scrolling is essential)
Stack                           (kept, but pick a meaning — see §7.8)
Label                           (kept; gains a `wrap` property)
Button                          (kept)
Checkbox                        (added — cheap, expected)
Input                           (kept; single-line text only in v0.7)
List                            (kept; scope = single-select strings)
Progress                        (kept)
Spinner                         (kept — note: §8 milestone order
                                 leaves this for last, which is fine)
```

Removed from v0.7: **`Table`** → its own milestone. Borders/titles
absorbed as properties on `TuiItem`/containers rather than a separate
widget (TBD — see §7.9).

For naming, note that QtQuick uses `Row`/`Column` (and
`RowLayout`/`ColumnLayout`). `Hbox`/`Vbox` is from GTK/wx idiom and
reads fine, but if we want maximum QML-native feel the QtQuick names
are an option. CLAUDE.md commits to `Hbox`/`Vbox`; flagging it but
not arguing against it — `Hbox` is unambiguous and avoids overlap
with QtQuick.Layouts terminology if a user happens to know both.

---

## 4. What QML gives us for free

The reason to do this in QML rather than reinventing in JS is that the
following come at zero implementation cost:

- **Property bindings**. `Label { text: "count: " + counter }` already
  works — when `counter` changes, the binding re-evaluates. We get
  invalidation tracking, not invalidation plumbing.
- **Default property + child list**. `Vbox { Label {} Button {} }`
  parses as parent-with-children with no extra wiring; QML's default
  property does it.
- **Signals/handlers**. `onClicked: { ... }`, `Component.onCompleted`,
  arbitrary signals on our types, all free.
- **States and transitions**. `State { name: "focused"; PropertyChanges
  { ... } }`. Useful for theming/focus styles. Transitions less so —
  smooth animation in a TUI is mostly spinners and progress bars.
- **`qmlRegisterType<T>`** publishes our C++ items to QML with
  property/signal/method introspection. This is the registration
  mechanism CLAUDE.md already commits to.
- **Component composition**. Users can define `MyButton.qml` once and
  use it everywhere; we don't have to build a component system.

## 5. What QML does *not* give us

These are the things we have to bring:

- **No layout primitives**. `Item.anchors`, `RowLayout`, `ColumnLayout`
  all live in QtQuick / QtQuick.Layouts. We have to ship our own.
- **No item base class.** `QQuickItem` is QtQuick. We need a `TuiItem`
  base with `x`, `y`, `width`, `height`, `visible`, `enabled`,
  `parent`, child list — modelled on `QQuickItem` but ours.
- **No render loop.** QtQuick has a scene graph rendering on a GL/SW
  backend driven by `QQuickWindow`. We need our own — likely a single
  function "render the whole tree to a cell buffer, diff, emit ANSI"
  triggered when any binding invalidates.
- **No input.** QtQuick handles mouse/keyboard via the windowing
  system. We have stdin in raw mode and have to parse the bytes
  ourselves.
- **Frame timing.** No vsync, no frame swap. We pick our own coalescing
  policy (probably: a 0-ms `QTimer::singleShot` armed on first
  invalidation, fires once per event-loop iteration).

The split is encouraging: QML brings the *binding/composition* half,
which is the half where reinventing is costly. We bring the
*render/input* half, which is mostly translation from existing
prior art (notcurses, Textual, termion, crossterm).

---

## 6. Recommendation

A concrete shape to start from. This is firm where I have confidence
and explicit about where it isn't (see §7).

### 6.1 Item tree

- `Tui.Item` — base class. Q_PROPERTYs: `x`, `y`, `width`, `height`,
  `visible`, `enabled`, `parent` (TuiItem*), default property for
  children. Mirrors QQuickItem deliberately so the mental model is
  familiar.
- **Two alternative root types** (exactly one per process):
  - `Tui.Screen` — fullscreen root. Owns the terminal lifecycle (raw
    mode, **alt screen**, cursor visibility, restore on destruction).
    Has a `focus` property and a `keyPressed(key, modifiers)` signal.
  - `Tui.InlineRegion` — inline root. Owns only the bottom `height`
    rows of the primary screen — **no alt-screen toggle**. Same item
    tree, same Yoga layout, same key handling (raw stdin), same
    `focus`/`keyPressed`. Adds a `log(str)` slot that erases the live
    region, prints the line (so it scrolls into native terminal
    scrollback as history), and redraws below. See §6.9 for the
    rendering mechanics that differ between the two.
- Layout containers: `Tui.Hbox`, `Tui.Vbox`, `Tui.Stack`,
  `Tui.SimpleGrid`, `Tui.ScrollView`. Compute child geometry from a
  layout pass.
- Widgets (v0.7 starter set): `Label` (with `wrap`), `Button`,
  `Checkbox`, `Input`, `List` (single-select strings), `Progress`,
  `Spinner`.
- Deferred to a later milestone (v0.7.1+): `Table` (heaviest
  interactive widget — its own scope), `Tree`, multi-select list,
  rich-text/markdown.

See §3.4–3.5 for how this set was derived from a comparison against
Textual / ink / Bubbles / Ratatui catalogs.

### 6.2 Layout: vendor Yoga

Don't invent a layout engine. Vendor Yoga (BSD-licensed, ~500 KB
source, no external deps, builds with CMake) and bind each `TuiItem`
to a `YGNode`. Layout containers configure the Yoga node's flex
properties on geometry change. Widget intrinsic size (a `Label`'s
preferred width is its text length, in cells) is reported via Yoga's
measure callback.

This single decision saves weeks of subtle layout bugs and gives users
flexbox semantics they likely already understand. The cost is one
extra build dep; on Buildroot we add it as a sub-package or vendor it.

(Alternative considered: hand-rolled stretch/space-around for Hbox/
Vbox only, no flex. Cheaper to start, expensive forever after — every
"can it do X" question becomes a yes/no rather than a "yes, set this
flex prop". Reject.)

**On reusing `QtQuick.Layouts`**: not viable. `QQuickLayout` and every
type in the module inherit from `QQuickItem`, and the module ships in
`libQt6QuickLayouts.so` which links `libQt6Quick.so` + `libQt6Gui.so` +
QPA. Importing it violates the no-QtQuick design principle (acceptance
criterion #14 would fail). Extracting the underlying `QGridLayoutEngine`
from `Qt6::Gui` is technically possible but it's a private `_p.h` API,
part of `Qt6::Gui`, and models Qt Widgets sizing (`QSizePolicy`) rather
than flexbox — strictly worse than Yoga on every axis.

What *is* worth reusing is the **`Layout.*` attached-property pattern**.
QtQuick.Layouts lets a child opt into layout-relevant properties without
the child class knowing it's in a layout (`Layout.fillWidth: true`,
`Layout.preferredWidth: 8`, etc.). We mirror the same idiom on top of
Yoga via a `TuiAttached` QObject registered with `QML_ATTACHED` +
`qmlRegisterUncreatableType`:

```qml
Hbox {
    Label  { text: "Name:"; Tui.preferredWidth: 8 }
    Input  { Tui.fillWidth: true }            // → Yoga flex: 1
    Button { text: "OK"; Tui.preferredWidth: 6 }
}
```

Mapping (all implemented):

| `Tui.*` attached property                | Yoga node config                                |
| ---------------------------------------- | ----------------------------------------------- |
| `Tui.fillWidth`, `fillHeight`            | `flexGrow: 1` along the relevant axis           |
| `Tui.preferredWidth/Height`              | width/height hint when not flexing              |
| `Tui.minimumWidth/Height`                | `YGNodeStyleSetMinWidth/Height`                 |
| `Tui.maximumWidth/Height`                | `YGNodeStyleSetMaxWidth/Height`                 |
| `Tui.alignSelf`                          | `YGNodeStyleSetAlignSelf` — string: `"auto"`, `"center"`, `"flex-start"`, `"flex-end"`, `"stretch"`, `"baseline"` |
| `Tui.flexGrow`                           | `YGNodeStyleSetFlexGrow` — explicit grow factor (overrides `fillWidth/Height` default of 1) |
| `Tui.flexShrink`                         | `YGNodeStyleSetFlexShrink` — explicit shrink factor (default -1 = unset) |
| `Tui.margins`                            | `YGNodeStyleSetMargin(YGEdgeAll)` — all-edges shorthand |
| `Tui.leftMargin/topMargin/rightMargin/bottomMargin` | per-edge margin overrides |

`fillWidth`/`fillHeight` set grow=1, shrink=0 by default; explicit
`flexGrow`/`flexShrink` takes priority when both are set, allowing
proportional sizing (e.g. `Tui.flexGrow: 2` for a 2:1 split).

Grid-specific properties (`Layout.row`, `columnSpan`) don't map
(flexbox ≠ grid) and are out of scope for v0.7.

To enforce the no-QtQuick rule beyond `ldd`, add a CMake/CI check that
fails the build if any `.qml` under `tests/` or `examples/` contains
`import QtQuick` — cheap regression guard.

### 6.3 Render pipeline

- **Cell buffer**: a `QVector<Cell>` of size `cols * rows` where
  `Cell { QChar ch; uint16_t fg, bg; uint8_t attrs; }` (bold, underline,
  reverse, etc., as flags). Two of these — front buffer (what's on
  screen) and back buffer (what we just rendered).
- **Render pass**: depth-first traversal from `Screen` root, each item
  paints into the back buffer using its layout-computed rect as a
  clip. Background-to-foreground in tree order.
- **Diff and emit**: walk both buffers, find runs of differing cells,
  emit `ESC[row;col H` cursor moves followed by styled text. Coalesce
  same-style runs. This is the inner loop — keep it tight, no
  allocations per cell.
- **Trigger**: any invalidation (binding fires, layout reports dirty,
  geometry changes) arms a 0-ms `QTimer::singleShot`. The handler
  performs at most one render per event-loop iteration. This is
  Textual's coalescing strategy and it works because no terminal user
  can perceive 16ms latency.

I am explicitly *not* recommending Textual's segment-list compositor
for v0.7. Cell buffers are simpler, fast enough at terminal sizes,
and easier to reason about. If wide-character handling gets painful
we revisit (see §7.4).

### 6.4 Input

- `Screen` opens stdin via `QSocketNotifier(STDIN_FILENO, Read)`.
- A small state-machine parser converts incoming bytes into key events
  (`Key::Up`, `Key::F1`, printable chars, modifiers). The escape-
  sequence space is large but well-known; lift the table from
  crossterm or notcurses, don't invent.
- Focus is a `TuiItem*` property on `Screen`. Key events bubble
  upward from the focused item until handled. Containers can implement
  Tab navigation.
- Mouse and bracketed paste deliberately deferred (see §7).

### 6.5 Terminal lifecycle

`Tui.Screen` constructor:

1. Stash original `termios` (`tcgetattr`).
2. Set raw mode (`cfmakeraw` + restore some signals).
3. Switch to alt screen (`ESC[?1049h`), hide cursor (`ESC[?25l`).
4. Install `QSocketNotifier` on `SIGWINCH` self-pipe for resize.
5. Install `std::atexit` handler that restores everything — and the
   same handler runs from the destructor and from a `qInstallMessage
   Handler`-mediated fatal-message hook. *Restoring the terminal on
   crash is more important than every other feature combined.*

### 6.6 Invocation

Recommendation: no special flag. `qorejs ui.qml` already dispatches to
QML mode. If the QML tree's root is a `Tui.Screen`, the Screen
constructor takes over the terminal. If it's a plain `QtObject`, we
behave as today.

Rationale: keeps the CLI minimal, makes the file self-describing
(`import Tui 1.0` declares intent), and avoids a `--tui` flag that
encodes information already present in the document.

The one wart: stdout is normally a pipe-friendly text stream, and a
`Tui.Screen` script claims it for ANSI. That's fine — opening alt
screen makes this obvious to the user. Scripts that want both can
still write to stderr.

### 6.7 Inline mode (`Tui.InlineRegion`) — specifics

Shared with `Tui.Screen`: raw stdin, key parser, Yoga layout, cell
buffer, ANSI emitter, SIGWINCH handling.

Different from `Tui.Screen`:

- **No alt screen, no clear-on-start.** The region is allocated by
  emitting `height` newlines on startup so the shell prompt scrolls up
  by that amount; the region then lives at the cursor's new position.
- **Cell buffer is `cols × height`, not full screen.** Render pass
  clips to the region. Layout sees `height` as the available height.
- **Repaint anchor is the saved cursor row at region start.** Each
  frame: cursor up to region top, emit changed cells, cursor restore.
  We do *not* use `ESC[s`/`ESC[u` — they don't survive scroll. Track
  the row delta ourselves and re-anchor on SIGWINCH and on every
  `log()`.
- **`log(str)` API**:
  1. Cursor to region top, clear from cursor to end of screen
     (`ESC[J`).
  2. Print `str + "\n"` — this writes at the now-empty region row;
     because the bottom of the screen, the terminal scrolls it into
     scrollback naturally.
  3. Redraw the region's back buffer at the (now shifted) row.
  Any binding-driven output that the script wants in history goes
  through `log()`; anything inside `Tui.Item` widgets renders normally
  in the live region.
- **Stdout discipline becomes an API contract.** `console.log` from a
  script callback would tear the frame *and* permanently corrupt the
  scrollback. While an `InlineRegion` is active, Qt's message handler
  is redirected to route `console.log`/`info` through `log()`
  automatically (warn/error through `log()` with a styled prefix).
  Bindings that write to stdout directly (rare — only `QTextStream`
  on stdout, which scripts shouldn't do here) are documented as
  user-error. Same redirect applies to `Tui.Screen`, but there the
  consequence is a torn frame rather than corrupted history.
- **Resize**: SIGWINCH may change `cols` but normally not the
  region's `height` (which we own). We re-flow horizontally and
  redraw. If `rows` drops below `height`, we shrink to `rows - 1`
  and warn once.
- **Exit**: leave the region painted with its final state (the
  `cargo build` / `npm install` pattern), or clear it (`log()`-style
  with no replacement) depending on a `clearOnExit` property,
  default false.
- **Interactive widgets work the same.** `Input`, `Button`, `List`,
  `Checkbox` all receive `keyPressed` events; focus traversal is
  scoped to the region. Modals/overlays (`Tui.Stack` as z-stack)
  are *not* available in inline mode — there's no room above the
  region to draw into.

What inline mode rules out: full-screen layouts, popups outside the
band, the §7.8 z-stack `Stack`. What it adds: scriptable history,
copy-paste of past output works, Ctrl+C leaves a useful trace, and
the script composes cleanly with shell pipelines.

### 6.8 Repository layout

```
src/tui/
├── tui_item.{cpp,h}          # base item, geometry, Yoga node
├── tui_screen.{cpp,h}        # root, terminal lifecycle, render driver
├── tui_layout.{cpp,h}        # Hbox/Vbox/Stack/Grid (Yoga config)
├── widgets/
│   ├── label.{cpp,h}
│   ├── button.{cpp,h}
│   ├── input.{cpp,h}
│   ├── list.{cpp,h}
│   └── progress.{cpp,h}
├── render/
│   ├── cell_buffer.{cpp,h}
│   ├── ansi_emitter.{cpp,h}
│   └── unicode_width.{cpp,h}  # wcwidth wrapper, CJK/emoji
├── input/
│   ├── key_parser.{cpp,h}
│   └── key.h                  # enum Key { Up, Down, ... }
├── terminal/
│   ├── raw_mode.{cpp,h}       # termios save/restore
│   └── signals.{cpp,h}        # SIGWINCH self-pipe
└── register_tui.{cpp,h}       # qmlRegisterType<T>("Tui", 1, 0, ...)
```

Mirrors `src/qt_bindings/` discipline: one class per pair of files,
one registration source of truth.

### 6.9 Testing

- **Renderer tests**: instantiate items into an in-memory cell buffer
  (no PTY, no terminal), assert on cell contents. Fast, deterministic,
  CI-friendly.
- **Key-parser tests**: feed byte sequences, assert key events.
- **Layout tests**: build a tree, run layout, assert rects.
- **Integration tests**: a small PTY harness (`forkpty`) that runs a
  real `qorejs ui.qml` and reads back the ANSI bytes. Verify diff
  output is small after a single property change. Optional / later —
  unit tests cover most of it.

---

## 7. Open questions

Things I do not want to commit to without first contact.

### 7.1 Mouse support

Worth it (modal pickers, click-to-focus, scroll wheel) but the input
parser gets noticeably hairier (X10 vs SGR vs URXVT modes, 1006 vs
1015 vs 1005 encoding). Suggest: ship v0.7 keyboard-only, add a
`Screen.mouseEnabled: true` switch in v0.7.1 once the rest is stable.

### 7.2 Image protocols (Sixel, Kitty graphics, iTerm2 inline)

Tempting on embedded targets (RPi terminal can do sixel via foot/mlterm). Adds
lots of surface. Defer entirely; revisit only if a concrete
dashboard use case arrives.

### 7.3 Theming / styling DSL

Textual ships TCSS; ink uses inline props. QML can do either via
property assignment, but a *theme* (one place that sets foreground
colour for all `Button` instances) is awkward without something like
attached properties or a top-level theme object.

Open: prototype both and see which feels less bad in a real `.qml`
file. Don't design this in the abstract.

### 7.4 Wide characters and grapheme clusters

`wcwidth(3)` gets us 80% there. The remaining 20% (emoji ZWJ
sequences, regional indicator pairs, variation selectors) is where
hand-rolled cell buffers get embarrassing. If it becomes a problem,
escape hatch is to switch the renderer to Textual's segment-list
model — but it's a bigger change than it looks. Decide based on
real bug reports, not speculation.

### 7.5 Coexistence with QML's existing `Item`

If a user accidentally writes `import QtQuick 2.15` we will pull in
QtQuick. We probably want a build-time assertion (or a runtime
warning) that QtQuick is not loaded. Simple, but worth remembering.

### 7.6 Stdout discipline

If a script does `console.log("hi")` from inside a `Tui.Screen`
callback, that text goes straight into the alt screen and corrupts
the frame. Options: (a) redirect Qt's message handler to write to a
log file while a Screen is active, (b) buffer log output and replay
to stderr on exit, (c) document and ignore. Suggest (a) — make
`Tui.Screen` install a log redirect on construction, restore on
destruction. The same scripts can still use a real logging API for
intentional output.

For `Tui.InlineRegion` this is *not* an open question — the redirect
target is the region's `log()` slot, which routes intentional output
into the terminal's native scrollback above the live region. See §6.7.

### 7.7 Resize storm

Holding a terminal corner and dragging fires many `SIGWINCH`s per
second. We need to coalesce — the same 0-ms timer used for render
invalidation already handles this if SIGWINCH triggers an
invalidation rather than a synchronous re-layout. Worth verifying
with `mosh`-style stress testing.

### 7.8 What does `Tui.Stack` mean? — **resolved**

Decision: `Tui.Stack` = **content switcher** (shows exactly one child
at a time, picked by `currentIndex`). This matches Qt's existing
convention — `StackLayout` in `QtQuick.Layouts` has the same
semantics — and is consistent with the `Tui.*`-mirrors-`Layout.*`
decision in §6.2.

The other two meanings get separate types when needed:

- **Z-overlay / modal** → `Tui.Popup` (matching QtQuick.Controls'
  `Popup` name). **Implemented v0.10** — see milestone 15.
- **Navigation / screen stack** → `Tui.ScreenStack` if/when push-pop
  full-screen navigation is needed. Probably never in v0.7; scripts
  can swap a `Tui.Stack`'s `currentIndex` for the same effect.

### 7.9 Borders: widget vs. property

Ratatui makes `Block` (border + title + padding) the most-used
widget — every other widget is wrapped in one. Textual makes border
a CSS property of any widget. QML idiom strongly favours the
property approach: `Vbox { border: true; borderTitle: "Files" }` is
declarative and composes with bindings. Recommend the property
approach, but it implies every container's render path checks border
props — small cost, paid everywhere.

---

### 7.10 Key event API shape

`Screen.keyPressed(key, modifiers)` signal — but what types?

- `key`: integer enum (`Tui.Key.Up = 0x1001`, mirrors `Qt.Key_*`
  idiom) or string (`"Up"`)?
- `modifiers`: bitflag enum (`Tui.Mod.Ctrl | Tui.Mod.Shift`) or
  object (`{ ctrl: true, shift: true }`)?

Recommend enum + bitflag for both — cheaper at the binding layer and
matches Qt convention. Decide when wiring the parser in milestone 5.

### 7.11 Focus model — **resolved**

QtQuick has `activeFocusOnTab` + `KeyNavigation` attached properties.
Worth mimicking, but: tab order by declaration vs. explicit
`Tui.tabIndex`? Containers walk their own children for `nextFocus()`,
or `Screen` walks the whole tree? Decide in milestone 5–6.

**Resolved:** `Screen`/`InlineRegion` (i.e. `TuiScreenBase`) walks the
whole tree depth-first in declaration order — no `Tui.tabIndex`. Tab /
Shift-Tab cycle this order (milestone 5). Milestone 13 added 2-D
*directional* navigation on arrow keys (Qt `StrongFocus` / Textual
model): `keyEvent` returns `bool`; an unmodified arrow the focused
widget doesn't consume bubbles to `TuiScreenBase` and drives
`focusInDirection()`, a geometry-based nearest-neighbour search. No
explicit `KeyNavigation`-style per-item link targets — neighbours are
computed from Yoga rects.

### 7.12 Ctrl+C in raw mode

Raw mode swallows SIGINT. Options: (a) re-raise so the script's
`onSignal("SIGINT")` handler fires normally; (b) translate to a
`Screen.interrupted` / `InlineRegion.interrupted` signal; (c) both.
Recommend (c). Decide in milestone 1 (terminal lifecycle).

### 7.13 Single root enforcement

Only one `Tui.Screen` *or* `Tui.InlineRegion` per process — they
both claim the terminal. Enforce by assertion in the constructor
(throw JS error if a second is created), or just document?
Recommend assertion. Decide in milestone 1.

### 7.14 Worker + TUI

A `Worker` thread cannot own a `Screen`/`InlineRegion` — the terminal
is process-wide and `termios` is global. Hard-error (a) or silent
no-op (b)? Recommend (a) so the failure surfaces. Decide in milestone 1.

### 7.15 `.mjs` + TUI

`import Tui 1.0` is QML syntax. `.mjs` scripts can `importModule()`
the binding namespace but can't instantiate `Tui.*` items declaratively
(no component tree). Probably "not supported, document it" — though
imperative tree construction from JS *could* be made to work if a use
case appears. Decide if/when asked.

## 7a. Decisions locked in before coding

Resolved during planning. Captured here so step 1 doesn't re-litigate.

- **Yoga sourcing: CMake `FetchContent`.** Pinned to a specific Yoga
  release tag in the top-level `CMakeLists.txt`. Dev builds resolve at
  configure time; offline/Buildroot builds populate the same source via
  a tarball cached in `dl/` (Buildroot's standard pattern). License
  files (Yoga is MIT) copied to `third_party/yoga/LICENSE` for
  redistribution.
- **Cell codepoint type: `uint32_t` (UCS-4).** A `QChar` (UTF-16)
  cell can't represent BMP-outside codepoints — emoji and many CJK
  extensions would break. Cost is 4 bytes/cell instead of 2 — negligible
  at terminal sizes (200×60 = 48 KB per buffer × 2 buffers = 96 KB).
  A small `ucs4FromQString(const QString&)` / `qstringFromUcs4(uint32_t)`
  helper lives in `src/tui/render/unicode_width.{cpp,h}`.
- **Color model: 16 / 256 / truecolor, with auto-degradation.**
  At startup, `Tui.Screen`/`InlineRegion` reads `$COLORTERM`
  (`truecolor`/`24bit` → truecolor), `$TERM` (`*-256color` → 256, else
  16), with `$NO_COLOR` forcing monochrome. ANSI emitter formats per
  cell using the negotiated palette. Truecolor inputs (`color: "#ff8800"`)
  are quantised down on 256/16 terminals via a lookup table. Single
  one-line warning to stderr (before `Screen` takes the terminal) if
  capability had to be guessed.
- **`Tui.Stack` semantics: content switcher.** See §7.8.

## 7b. Summary: decisions left for future-you

Quick index so you don't have to re-skim all of §7. Grouped by when
the answer is needed.

### Decide while coding (won't block step 1, will block later steps)

| # | Open question | Blocks step | Recommendation |
| - | ------------- | ----------- | -------------- |
| §7.6 | Stdout discipline (fullscreen Screen) — redirect, buffer, or document? | 1 | (a) redirect to log file while Screen active |
| §7.10 | Key event API: enum vs string, bitflag vs object | 5 | enum + bitflag |
| §7.11 | Focus model: declaration order vs `Tui.tabIndex`; tree walk vs container-local | 5–6 | mimic QtQuick's `activeFocusOnTab` + `KeyNavigation` |
| §7.12 | Ctrl+C: re-raise SIGINT / `interrupted` signal / both | 1 | both |
| §7.13 | Single-Screen enforcement: assert vs document | 1 | assert |
| §7.14 | Worker + TUI: hard-error vs no-op | 1 | hard-error |
| §7.15 | `.mjs` + TUI: support or document-out | when asked | document as unsupported |
| §7.9 | Borders: widget vs property on container | 4 | **resolved v0.8**: property on `TuiItem` (`border`/`borderTitle`/`borderFg`/`borderBg`), box-drawing chars, Yoga padding |
| §7.7 | Resize storm: coalesce via 0-ms timer, or different scheme | 9 | reuse the render-invalidation timer |

### Wait for first real use (decide on first contact)

| # | Open question |
| - | ------------- |
| §7.1 | Mouse support — **resolved v0.8**: SGR extended mouse, `Screen.mouseEnabled`, `TuiItem.mouseEnabled`, click-to-focus, scroll wheel. Modeled on QtQuick `MouseArea`: separate `pressed`/`released`/`positionChanged`/`wheel` signals with `TuiMouseEvent` payload, `ev.accepted` default-true, bubbles through mouseEnabled ancestors when ignored, implicit press-to-release grab. |
| §7.2 | Image protocols (Sixel, Kitty graphics, iTerm2 inline) — defer entirely |
| §7.3 | Theming / styling DSL — prototype in real `.qml`, see what feels least bad |
| §7.4 | Wide chars / grapheme clusters beyond `wcwidth(3)` — fix on bug reports |
| §7.5 | Coexistence with QtQuick (accidental `import QtQuick`) — CMake guard added in §6.2, but a runtime check might still be wanted |

### Pointers to design decisions made elsewhere

- TUI + GUI hybrid (X11/Wayland) — out of scope; would be a separate
  `qorejs-gui` build flag, not auto-detected. See chat history; not
  in this doc yet (add if revisited).
- v0.7 widget catalog scope — see §3.5. `Table`/`Tree`/multi-select
  list deferred past v0.7.

## 8. First milestones (suggested order)

1. **Skeleton + termios** ✓.
2. **Cell buffer + ANSI emitter** ✓.
3. **`Tui.Item` + one widget (`Label`)** ✓.
4. **Yoga integration** ✓.
5. **Input + focus** ✓. `QSocketNotifier` on stdin, key parser
   (`key_parser.cpp`), `focus`/`activeFocus` on TuiItem, `keyPressed`
   signal with bubbling from focused item → parent chain → Screen.
   `Key.*` and `Mod.*` enum singletons exposed as globals. `Tab`/`Shift-Tab`
   focus cycling. `Ctrl-C` → `interrupted()` signal + `exit(0)`.
   Escape-timeout (50 ms) to distinguish `Esc` from CSI sequences.
6. **`Button` and `Input`** ✓. First interactive widgets. `Button`
   renders `[ text ]` with reverse-on-focus, Enter/Space triggers
   `clicked`. `Input` has cursor movement (Left/Right/Home/End),
   Backspace/Delete, `maximumLength`, `placeholderText`, `accepted`
   signal on Enter. `Tui.alignSelf` (string), `Tui.flexGrow`,
   `Tui.flexShrink` attached properties added.
7. **Diff-based render** ✓. Front/back buffer comparison; only emit
   changed runs.
8. **`List` and `Progress`** ✓. `List`: single-select string list with
   `model`/`currentIndex`/`currentItem`/`prefix`, keyboard navigation
   (Up/Down/Home/End/PageUp/PageDown), scrolling, `accepted` signal.
   `Progress`: horizontal bar with `value` (0–1), `filledChar`/`emptyChar`,
   `showPercent`. Both follow existing widget patterns (TuiItem subclass,
   Yoga measure function, paint into CellBuffer).
9. **Resize** ✓. SIGWINCH self-pipe (`TuiScreen::sigwinchHandler` →
   pipe → `QSocketNotifier` → `scheduleRender()`). `columns`/`rows`
   read-only properties, `resized` signal. Full redraw forced on
   dimension change (diff against mismatched buffers is wasteful).
10. **`Tui.InlineRegion`** ✓. Same item tree, no alt-screen, owns
    bottom N rows. `TuiScreenBase` extracted from `TuiScreen` (shared
    focus, key dispatch, Yoga, paint, stdin, SIGWINCH). `RawMode`
    parameterized for alt-screen vs inline. ANSI emitter `startRow`
    for region-relative addressing. `log()` slot + console redirect.
    `regionHeight`, `clearOnExit`, `logged` signal.
    Examples: `tui-progress-3.qml` (cargo-style) and `tui-prompt.qml`
    (interactive prompt).
11. **Extended widget set + clipping** ✓. Covered by existing examples
    (`tui-process.qml`, `tui-dashboard.qml`, `tui-progress-3.qml`,
    `tui-prompt.qml`). Added five new widgets:
    - `Spinner` — animated indicator, 4 styles (dots/line/box/star).
    - `Table` — multi-column data with headers, selection, scroll,
      keyboard nav, `accepted` signal.
    - `Grid` — 2D layout via Yoga flex-wrap, `columns` property.
    - `ScrollView` — scrollable container with private `CellBuffer`,
      viewport clipping via `clipsChildren()`.
    - `Canvas` — isolated render region for TUI-in-TUI embedding,
      programmatic drawing (`drawText`/`drawCell`/`clear`) +
      declarative children.
    Infrastructure: `CellBuffer::blit()` rectangular copy with
    wide-char edge handling; `clipsChildren()` virtual in `TuiItem`
    checked by `paintTree()`; `applyLayoutResults()` and
    `insertChild()` made virtual; layout members moved to protected.
    Examples: `tui-spinner.qml`, `tui-table.qml`, `tui-grid.qml`,
    `tui-scrollview.qml`, `tui-canvas.qml`.
    `TuiItem::acceptsTab()` virtual (default false); when true,
    Tab is delivered to the focused widget instead of focus navigation.
    `TextEdit` — multi-line editor widget: `text`/`lineCount`/
    `cursorRow`/`cursorCol`/`readOnly`/`fg`/`bg`, Yoga measure func,
    vertical scroll, Tab inserts 4 spaces (acceptsTab=true).
    Live editor example (`examples/tui/live-editor/`): split-screen
    QML editor (TextEdit) + Canvas preview via `Qt.createQmlObject`,
    400ms debounce timer, Ctrl+S save, file load via `argv[1]`.
12. **TUI polish** ✓. `Stack` — content switcher (one child at a time,
    `currentIndex`/`count`). `Checkbox` — toggle widget
    (`text`/`checked`/`toggled`); toggles on Space/Enter
    (`keyEvent`) and on mouse press (`mousePressEvent`), both routed
    through a private `toggle()` so `toggled` fires identically for
    keyboard and mouse. Border properties on `TuiItem`
    (`border`/`borderTitle`/`borderFg`/`borderBg`), box-drawing
    chars with centered title, `CellBuffer::drawBorder()`, Yoga
    padding of 1 cell when border enabled. Mouse support modeled on
    QtQuick `MouseArea`: `TuiItem.mouseEnabled` opts items into hit
    testing; `Screen.mouseEnabled` additionally toggles SGR mouse
    tracking (`?1002h` + `?1006h`). Per-action signals on TuiItem:
    `pressed`/`released`/`positionChanged`/`wheel`, each delivering a
    `TuiMouseEvent` (`button`, `x`, `y`, `modifiers`, `wheelDelta`,
    `accepted`). Dispatcher hits the deepest mouseEnabled target; on
    press grants implicit grab routing subsequent move/release until
    release. `ev.accepted` defaults to true; setting it false bubbles
    to the next mouseEnabled ancestor (eventually reaching Screen).
    Click-to-focus on the accepting item if focusable (independent of any
    `mousePressEvent` override).
    `MouseEvent`/`MouseAction` in key.h are internal SGR-parser types;
    SGR mouse parsing lives in `KeyParser`.
    Widget-level handlers: `Button` press→`clicked`; `Checkbox`
    press→toggle; `List`/`Table` press→select row + wheel→scroll (Table
    accounts for its header row); `ScrollView` wheel→scroll; `Input`/
    `TextEdit` press→position cursor at the clicked cell (TextEdit maps
    the cell to a UTF-16 index honoring wide chars, and wheel-scrolls by
    moving the cursor since it has no independent scroll offset).
    Examples: `tui-stack.qml`, `tui-settings.qml`, `tui-borders.qml`,
    `tui-mouse.qml`. Mouse dispatch tests:
    `tests/test_tui_mouse_{click,bubble,scroll,focus,table,textedit,input}.sh`
    drive a PTY and inject SGR sequences.
    `Input`/`TextEdit` `overwriteMode` property (mirrors Qt's
    `QTextEdit.overwriteMode`): `Insert` toggles it; typed chars replace
    the char under the cursor (up to line end) instead of shifting. Cursor
    aspect tracks the mode — `AttrUnderline` caret (insert) vs `AttrReverse`
    block (overwrite). Tests: `tests/test_tui_overwrite_{input,textedit}.sh`
    inject `ESC[2~` then a char over a PTY.
    Real hardware cursor (replaces the painted cell in the common case): the
    focused text widget drives the actual terminal cursor via CUP + DECSCUSR
    appended per frame — blinking bar `ESC[5 q` (insert), blinking block
    `ESC[1 q` (overwrite); native blink, zero CPU. New `TuiItem::cursorInfo
    (col,row,shape)` virtual (0-based buffer cell + DECSCUSR code, false =
    none/out-of-view); `TuiScreenBase::appendCursorSequence(out,startRow)`
    emits CUP+shape+`?25h` or `?25l`, called from both `doRender`s with the
    emitter's `startRow`. `Screen.hardwareCursor` property (default true);
    `TuiItem::hardwareCursorActive()` (screen + `hardwareCursor` + no
    `clipsChildren`/virtual-surface ancestor) is the single switch — text
    widgets paint the synthetic cell only when it's false, so there's never a
    double cursor and ScrollView/Canvas descendants keep the painted cell.
    `RawMode` restore prepends `ESC[0 q` (covers atexit/signal hooks). Tests:
    `tests/test_tui_hwcursor_{input,overwrite,button,scrollview,off,restore}.sh`
    assert the emitted bytes via `lastOutputString()` / raw transcript.
13. **Arrow-key directional focus navigation** ✓. Supplements Tab/Shift-Tab
    (declaration-order cycling) with 2-D spatial focus on the arrow keys,
    modeled on Qt `StrongFocus` / Textual's `focus_left/right/up/down`.
    `TuiItem::keyEvent` changed from `void` to `bool` (true = consumed);
    all widget overrides updated. Dispatch in `TuiScreenBase` bubbles the
    key from the focused item up the parent chain, stopping at the first
    handler that returns true (or that moves focus). If it reaches the
    screen unhandled AND is an **unmodified** arrow, `focusInDirection()`
    picks the nearest focusable neighbour: half-plane filter in the travel
    direction → prefer candidates whose perpendicular span overlaps →
    nearest-edge (along-axis) distance → perpendicular centre distance →
    tree order. No wrap-around at edges. Widgets that already consume
    arrows (Input, TextEdit, List, Table, ScrollView) own them fully —
    focus does **not** escape at a boundary; Tab leaves them ("widget owns
    arrows" camp, like ncurses/Textual/Qt, not the tview/GTK
    boundary-escape camp). Lives on `TuiScreenBase`, so `Screen` and
    `InlineRegion` share it. Shift/Ctrl+Arrow left unconsumed (reserved
    for future selection / word-nav). Viewport clipping (resolved):
    `itemScreenRects()` maps each focusable item into absolute screen space
    through its clipping ancestors — translating by each container's screen
    origin minus its scroll offset (`TuiItem::contentScrollX/Y()`) and
    intersecting with the container's viewport — and returns false when the
    item is scrolled/clipped entirely out of view, so directional navigation
    skips targets the user can't see.
    Example: `tui-arrow-nav.qml`. Tests: `test_tui_arrow_nav.sh`
    (grid + no-wrap, all four directions), `test_tui_arrow_input.sh`
    (Input keeps focus on arrows, Tab still leaves), `test_tui_arrow_inline.sh`
    (InlineRegion inheritance), `test_tui_arrow_scroll_clip.sh` (a button
    scrolled out of a `ScrollView` viewport is never chosen as a target).
14. **Standalone `Tui` QML module + `qoreml` host** ✓ (closes out the
    TUI line through v0.9). The `src/tui/` widget set is now a
    self-contained, dynamically loadable QML plugin built by
    `qt_add_qml_module` — declarative `QML_ELEMENT`/`QML_NAMED_ELEMENT`
    macros (the imperative `register_tui.{cpp,h}` is gone), installed to
    the Qt QML import path (`build/qml/Tui/`), with ZERO dependency on
    qorejs core. Any QML host (`qml`, `qmlscene`, qorejs, the new `qoreml`)
    can `import Tui 1.0`. qorejs is demoted to a host: it adds
    `<exe-dir>/qml` + `$QOREJS_QML_PATH` (and Qt's `$QML_IMPORT_PATH`) to
    the engine import path and imports the plugin — it does NOT link it.
    `qoreml` (`src/qoreml_main.cpp`) is the minimal sibling host: bare
    `QCoreApplication` + `QQmlEngine` linking only `Core`+`Qml` (no
    QtGui/QtQuick, no system bindings, no JS globals) — the leanest
    runner for a `Tui` (or any non-QtQuick) `.qml`. Async/lifecycle
    bindings (Process, TcpSocket, TcpServer, UdpSocket,
    FileSystemWatcher, NetworkAccessManager, DBusInterface, GpioChip)
    moved out of the host-agnostic `Tui` module into a qorejs-owned `Qore`
    URI (`src/qt_bindings/register_qml_bindings.cpp`), dual-exposed as
    `new QTcpSocket()` in JS and `TcpSocket {}` after `import Qore 1.0`.
    The `Key`/`Mod` enums are shared via a local `JsKeys` wrapper sourced
    from `tui/input/key.h` rather than linking the module. Portable quit:
    `Qt.quit()`/`Qt.exit(n)` wired into qorejs's exit path so they work on
    qorejs and qoreml alike. Examples/tests relocated under
    `examples/tui/` and `tests/tui/`; dual-host smoke test
    (`tests/tui/test_tui_qoreml.sh`), `run-qoreml.sh`/`run-qml.sh`
    launchers. Follow-up correctness fixes: ScrollView viewport sizing
    (decouple content from flex layout), `Screen.columns/rows` binding
    (was frozen at 0 until first resize), viewport-clipped focus nav,
    test-runner stdin drain. Version bumped to `0.9.0`. Full suite green.
15. **`Tui.Popup` — floating overlays / modal dialogs** ✓ (v0.10, resolves
    §7.8's deferred z-overlay). A `Popup` (`src/tui/tui_popup.{cpp,h}`) is a
    `TuiItem` declared inside a `Screen`; its Yoga node is
    `YGPositionTypeAbsolute` so it never disturbs sibling layout, and while
    `open` it is centered in the terminal and painted on top. Properties:
    `open`, `modal` (default true), `closeOnEscape` (default true),
    `closeOnClickOutside` (default false), `dim` (default true); signals
    `opened`/`closed`; `Q_INVOKABLE close()`/`toggle()`. The orchestration
    lives on the shared `TuiScreenBase` so `Screen` gets it (InlineRegion
    opts out via `overlaysSupported()`):
    - `TuiItem::isOverlay()` virtual (default false; `Popup` true) — the
      in-tree `paintTree()` skips overlay children; `paintOverlays()` draws
      the open overlays last (optional `CellBuffer::applyDim()` of the
      background, an opaque panel fill per overlay, then its subtree).
    - `addOverlay`/`removeOverlay` keep a z-ordered stack plus a parallel
      saved-focus vector (`QPointer`): opening saves the live focus and
      moves it into the popup; closing restores it.
    - Focus traversal (`focusNext`/`focusPrevious`/`focusInDirection`) runs
      against `activeScopeRoot()` (topmost overlay, else the screen).
    - `topModalOverlay()` confines mouse hit-testing to the popup and
      swallows background clicks (optionally closing on an outside press);
      `Escape` closes the topmost `closeOnEscape` popup before widgets see it.
    - Centering: `Popup::applyLayoutResults()` calls the base, then
      `TuiItem::translateSubtree(dx,dy)` to recenter the whole subtree
      without re-running Yoga.
    Incidental correctness fixes surfaced by the popup's visibility
    toggling: explicit width/height are stored separately
    (`m_explicitWidthValue/Height`) so a `display:none` render no longer
    zeroes them; a declaratively-set `border` reserves its 1-cell padding at
    `componentComplete` (a `Popup` has no `padding` property, so this is what
    insets its content). Example: `examples/tui/tui-popup.qml`. Tests:
    `tests/tui/test_tui_popup.sh` (inspect-based open/close/focus-scope),
    `tests/tui/test_tui_popup_escape.sh` (PTY Escape-to-close).

---

## 9. References

- [Textual: algorithms for high-performance terminal apps](https://textual.textualize.io/blog/2024/12/12/algorithms-for-high-performance-terminal-apps/)
- [Textual: Render and compose](https://textual.textualize.io/how-to/render-and-compose/)
- [Textual `_compositor.py`](https://github.com/Textualize/textual/blob/main/src/textual/_compositor.py)
- [ink (GitHub)](https://github.com/vadimdemedes/ink)
- [Reactive UI with ink and Yoga](https://gerred.github.io/building-an-agentic-system/ink-yoga-reactive-ui.html)
- [Slint (GitHub)](https://github.com/slint-ui/slint) — declarative DSL prior art
