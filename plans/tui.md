# v0.6 — TUI module (planning)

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
- Invocation: `dosjs ui.qml` with `import Tui 1.0` and a `Screen` root,
  or possibly `dosjs --tui ui.qml`.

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

CLAUDE.md proposes a v0.6 catalog of `Screen`, `Hbox`, `Vbox`, `Stack`,
`Grid`, `Label`, `Button`, `Input`, `List`, `Table`, `Progress`,
`Spinner`. Before committing, here's what the established frameworks
actually ship — that tells us what users expect from a TUI toolkit
and which of our proposed items carry their weight.

| Category      | Textual                                                    | ink (core)         | Bubbles (Bubble Tea)              | Ratatui                          | dosjs proposal           |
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
  simple-grid in v0.6, document the limitation, defer real grid.
- **`List`** — Textual ships *four* list-shaped widgets (`ListView`,
  `OptionList`, `SelectionList`, `Select`) precisely because "list" is
  ambiguous: scrolling vs. paginated, single vs. multi-select, items
  as widgets vs. items as strings. Pick one for v0.6 — recommend
  single-select string list with keyboard navigation; defer
  multi-select and arbitrary-widget items.
- **`Table`** — by far the heaviest interactive widget here. DataTable
  in Textual is ~2k lines; Bubbles' table is meaningfully complex.
  Cell rendering, column widths, scrolling in two dimensions, header
  rows, selection model. *Recommend pulling Table out of v0.6 and
  giving it its own milestone (v0.6.1 or v0.7).* The starter set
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

**Recommended revised v0.6 catalog** (12 types, swap-out shown vs.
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
Input                           (kept; single-line text only in v0.6)
List                            (kept; scope = single-select strings)
Progress                        (kept)
Spinner                         (kept — note: §8 milestone order
                                 leaves this for last, which is fine)
```

Removed from v0.6: **`Table`** → its own milestone. Borders/titles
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
- `Tui.Screen` — root. Owns the terminal lifecycle (raw mode, alt
  screen, cursor visibility, restore on destruction). Has a `focus`
  property and a `keyPressed(key, modifiers)` signal. There is exactly
  one Screen per process.
- Layout containers: `Tui.Hbox`, `Tui.Vbox`, `Tui.Stack`,
  `Tui.SimpleGrid`, `Tui.ScrollView`. Compute child geometry from a
  layout pass.
- Widgets (v0.6 starter set): `Label` (with `wrap`), `Button`,
  `Checkbox`, `Input`, `List` (single-select strings), `Progress`,
  `Spinner`.
- Deferred to a later milestone (v0.6.1+): `Table` (heaviest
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
for v0.6. Cell buffers are simpler, fast enough at terminal sizes,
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

Recommendation: no special flag. `dosjs ui.qml` already dispatches to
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

### 6.7 Repository layout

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

### 6.8 Testing

- **Renderer tests**: instantiate items into an in-memory cell buffer
  (no PTY, no terminal), assert on cell contents. Fast, deterministic,
  CI-friendly.
- **Key-parser tests**: feed byte sequences, assert key events.
- **Layout tests**: build a tree, run layout, assert rects.
- **Integration tests**: a small PTY harness (`forkpty`) that runs a
  real `dosjs ui.qml` and reads back the ANSI bytes. Verify diff
  output is small after a single property change. Optional / later —
  unit tests cover most of it.

---

## 7. Open questions

Things I do not want to commit to without first contact.

### 7.1 Mouse support

Worth it (modal pickers, click-to-focus, scroll wheel) but the input
parser gets noticeably hairier (X10 vs SGR vs URXVT modes, 1006 vs
1015 vs 1005 encoding). Suggest: ship v0.6 keyboard-only, add a
`Screen.mouseEnabled: true` switch in v0.6.1 once the rest is stable.

### 7.2 Image protocols (Sixel, Kitty graphics, iTerm2 inline)

Tempting on dOs (RPi terminal can do sixel via foot/mlterm). Adds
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

### 7.7 Resize storm

Holding a terminal corner and dragging fires many `SIGWINCH`s per
second. We need to coalesce — the same 0-ms timer used for render
invalidation already handles this if SIGWINCH triggers an
invalidation rather than a synchronous re-layout. Worth verifying
with `mosh`-style stress testing.

### 7.8 What does `Tui.Stack` mean?

The name maps to at least three legitimate widgets:

- **Z-stack / overlay**: children share a rect, painted back-to-front.
  Use case: modal dialogs, tooltips, popups over the main view.
- **Content switcher**: shows exactly one child at a time, picked by
  index or name. Pairs with a `Tabs` widget (Textual splits these
  cleanly: `ContentSwitcher` + `Tabs`).
- **Screen stack**: push/pop full-screen views (Textual's screen
  stack, `App.push_screen`). A different abstraction from layout —
  it's about navigation, not rendering.

All three are useful. Pick one for `Stack` (recommend **z-stack /
overlay** since it's the layout-shaped one and modals are needed
early), and rename the others if/when added (`ContentSwitcher`,
`ScreenStack`).

### 7.9 Borders: widget vs. property

Ratatui makes `Block` (border + title + padding) the most-used
widget — every other widget is wrapped in one. Textual makes border
a CSS property of any widget. QML idiom strongly favours the
property approach: `Vbox { border: true; borderTitle: "Files" }` is
declarative and composes with bindings. Recommend the property
approach, but it implies every container's render path checks border
props — small cost, paid everywhere.

---

## 8. First milestones (suggested order)

1. **Skeleton + termios**. `Tui.Screen` registered, takes raw mode on
   construction, restores on destruction. No rendering yet. A script
   that does `Screen { Component.onCompleted: exit(0) }` should leave
   the terminal usable. Get the *crash safety* right here — break the
   script with a thrown error, verify terminal restores.
2. **Cell buffer + ANSI emitter**. Single full-screen redraw on
   demand. Unit-test by rendering a hand-built buffer.
3. **`Tui.Item` + one widget (`Label`)**. No layout engine yet —
   widgets render at explicit `x`/`y`/`width`/`height`. Verify
   property bindings invalidate and re-render.
4. **Yoga integration**. `Hbox`/`Vbox` containers that configure Yoga
   nodes. `Label` reports intrinsic size via measure callback.
5. **Input + focus**. `QSocketNotifier` on stdin, key parser, focus
   property on `Screen`, `keyPressed` signal bubbling.
6. **`Button` and `Input`** — first interactive widgets. Tab-to-focus.
7. **Diff-based render**. Front/back buffer comparison; only emit
   changed runs.
8. **`List` and `Progress`** — round out the v0.6 widget set.
9. **Resize**. SIGWINCH self-pipe, layout invalidates, re-render.
10. **Stop for a real example.** Build a `top`-style process viewer
    in `examples/tui_top.qml`. Whatever hurts most in writing it is
    the next priority — *not* the next item on this list.

The discipline of step 10 is the most important thing in this
document. The list above is plausible but it's a list of features,
not a list of friction points. The friction will surface only when
someone tries to build a real UI on top.

---

## 9. References

- [Textual: algorithms for high-performance terminal apps](https://textual.textualize.io/blog/2024/12/12/algorithms-for-high-performance-terminal-apps/)
- [Textual: Render and compose](https://textual.textualize.io/how-to/render-and-compose/)
- [Textual `_compositor.py`](https://github.com/Textualize/textual/blob/main/src/textual/_compositor.py)
- [ink (GitHub)](https://github.com/vadimdemedes/ink)
- [Reactive UI with ink and Yoga](https://gerred.github.io/building-an-agentic-system/ink-yoga-reactive-ui.html)
- [Slint (GitHub)](https://github.com/slint-ui/slint) — declarative DSL prior art
