# TUI — Additional widgets (net-new scope)

Status: **design / backlog** (not yet implemented). Tracks the `001-tui.md`
header note ("What remains is net-new scope — `Tree`, multi-select `List`,
theming, image protocols") and the field-survey gaps in `001-tui.md` §3
(`001-tui.md:183–191`). Theming is its own document (`007-tui-themes-styles.md`);
this file is the widget backlog only.

All milestones 1–15 of `001-tui.md` shipped (v0.7–v0.10). The widget set today:
`Label`, `Button`, `Input`, `TextEdit`, `Checkbox`, `List` (single-select
strings), `Table`, `Progress`, `Spinner`, `ScrollView`, `Canvas`, `Grid`,
`Stack`, `Repeater`, `Popup`, `Hbox`/`Vbox`, `InlineRegion`, `Paintable`.
This plan covers what's missing.

---

## 0. Ground rules (apply to every widget below)

These mirror the existing widgets — read one before coding (`list.{h,cpp}`
is the richest reference; `checkbox.{h,cpp}` the simplest interactive one).

- **One widget = one `.{h,cpp}` pair** under `lib/tui/widgets/`. Sources are
  globbed (`file(GLOB_RECURSE … CONFIGURE_DEPENDS)` in `lib/tui/CMakeLists.txt`),
  so no source-list edit is needed. The generated `qmltyperegistrations.cpp`
  resolves bare-basename includes, so keep the basename unique.
- **Type exposure** is declarative: subclass `TuiItem`, add
  `QML_NAMED_ELEMENT(Name)` (Q-dropped, QtQuick-style). NO `qmlRegisterType`
  — the standalone `Tui` module uses the macro form. ZERO dependency on
  qorejs core (host-agnostic: `QObject` + QtQml + the `tui::` render layer
  only).
- **Rendering**: override `void paint(tui::CellBuffer&, tui::ColorTier)`.
  Self-sizing leaves install a Yoga measure func in the ctor
  (`YGNodeSetMeasureFunc(yogaNode(), fn)`, see `label.cpp:9–24`); call
  `YGNodeMarkDirty(yogaNode())` + `scheduleLayout()` when the measured
  content changes, `scheduleRender()` for paint-only changes.
- **Focus + keys**: set the `focus` property to participate; override
  `bool keyEvent(const tui::KeyEvent& e)` (`{ key, modifiers, text }` —
  the struct form landed with the REPL editing chords) returning `true` when
  consumed (arrow-consuming widgets own their arrows so directional nav
  can't escape — see `001-tui.md` §7.11 / the v0.8 focus model). Mouse:
  override `mousePressEvent`/`wheelEvent` (see `list.cpp`).
- **Colors resolve through Theme roles** (`007-tui-themes-styles.md` Tier 3,
  landed): use `themed(Role, fg, bg)` / `focusStyle()`; keep per-instance int
  props (`fg`/`bg`/…, `-1` = terminal default) as the explicit override that
  always wins. **Do not invent a parallel color story.**
- **Tests**: one `tests/tui/test-tui-<name>.sh` per widget (inspect-based;
  PTY-driven for interactive key/mouse paths — see existing
  `test-tui-popup*.sh`). **Examples**: one `examples/tui/tui-<name>.qml`.
- **No QtQuick** — verify `ldd build/qml/Tui/*.so` after each addition.

---

## 1. Ordering — read before picking a widget

> **RESOLVED (2026-06).** The Tier-1 Painter→TuiItem merge, Theme Tier-3, and
> the glyph layer have all shipped. The old "hard sequencing constraint" below
> (don't build widgets before the merge, or you rewrite every `paint()`) no
> longer applies: widgets now draw through `TuiPainter` via `beginPaint()`,
> resolve colors with `themed(Role, fg, bg)` / `focusStyle()`, and pick glyphs
> with `glyphPreset()` / `unicodeGlyphs()`. Build new widgets directly on this
> base — there is **no rework tax**. Strategy A/B below is kept for history.

<details><summary>Historical: the original sequencing constraint (obsolete)</summary>

There was **one hard sequencing constraint**, tying this plan to
`007-tui-themes-styles.md`:

> **The Tier-1 Painter→TuiItem merge (themes plan) rewrites every widget's
> `paint(CellBuffer&, ColorTier)` to draw through `TuiPainter`.** Every
> widget built here *before* that merge is one more `paint()` to rewrite
> later.

Two coherent strategies:

- **A — merge first (recommended if both tracks are in scope).** Do the
  themes plan's Tier-1 spike + rollout, *then* build these widgets on the
  unified paint base. No rework. Cost: new widgets wait.
- **B — high-value widgets first, accept rework.** Ship the two most-felt
  gaps (wrapping `Label`, multi-select `List`) now; they're self-contained
  and don't depend on theming. Accept that their `paint()` gets rewritten
  at merge time (mechanical).

</details>

**Status:** the first milestone (§8) — wrapping `Label`, `RadioButton`/
`RadioSet`, multi-select `SelectionList` — plus `Tree` (§4.1) are **DONE**
(`lib/tui/widgets/{label,radio,selectionlist,tree}.*`, tests under
`tests/tui/test-tui-{label-wrap,radio,selectionlist,tree}.sh`, examples under
`examples/tui/tui-{label-wrap,radio,selectionlist,tree}.qml`). `Switch`,
`Select`/`OptionList`, `DirectoryTree`, and Tiers 3–4 remain.

Within this plan, the dependency order between widgets:

```
Tier 0 (no deps, self-contained):  wrapping Label/Text · RadioButton/RadioSet · Switch
Tier 1 (builds on List/Popup):     multi-select List (SelectionList) · Select/OptionList
Tier 2 (new navigation primitive): Tree · DirectoryTree (DirectoryTree builds on Tree)
Tier 3 (shell, builds on Stack):   Tabs/TabbedContent · Header/Footer · Collapsible
Tier 4 (niche, defer):             Rule · Link · MaskedInput · Sparkline/Gauge · RichLog · Markdown/Digits
```

`Tabs` is built on the existing `Stack` (content switcher). `DirectoryTree`
is `Tree` + a filesystem model (pairs naturally with the `Qore` URI's
`QDir` binding — but keep `Tree` itself host-agnostic; the FS adapter can
live application-side or in a separate type). `Select` opens its dropdown in
a `Popup` (v0.10), so it depends on overlay support → fullscreen `Screen`
only (like `Popup`).

Recommended first cut, biggest value / smallest surface: **wrapping text**,
then **multi-select List**, then **Tree**.

---

## 2. Tier 0 — self-contained widgets (no widget deps)

### 2.1 Wrapping text — `wrap` on `Label` (preferred) or a `Text` type
**Why:** `Label` is single-line (measure func returns height `1`,
`label.cpp:18`). Log/help/about panes need word-wrapped multi-line text on
day one (`001-tui.md:236–240`). Frameworks split this out (`Static`/`Paragraph`)
but the QML-idiomatic move is a property on `Label`.

**Decision:** add `wrap` to `Label` rather than a new type (one fewer
element; matches QtQuick `Text.wrapMode`). New type only if the wrapping
logic bloats `Label` past the thin-wrapper bar.

**API (additions to `Label`):**
- `bool wrap` (default `false` — preserves today's single-line behavior and
  the green suite).
- `enum WrapMode { NoWrap, WordWrap, WrapAnywhere }` → `wrapMode` (optional;
  `wrap: true` ⇒ `WordWrap`). Keep minimal first: just `wrap`.
- read-only `int lineCount`.

**Implementation notes:**
- Measure func becomes **width-aware**: Yoga calls it with the available
  width + `YGMeasureMode`; when `wrap`, compute wrapped height for that
  width (greedy word-wrap over `ucs4FromQString` + `charWidth`, the same
  primitives `labelMeasureFunc` already uses). Return `{usedWidth, lines}`.
  This is the first widget to actually *use* the width args (currently
  ignored, `label.cpp:8`).
- `paint()` re-wraps to the laid-out content width and writes line by line.
- Wide chars: rely on `charWidth`/`wcwidth` (good enough per `001-tui.md` §7.4);
  don't break a word across a double-width cell.

**Effort:** ~0.5–1 day. **Tests:** wrap at known width → known lineCount;
`wrap:false` cell-identical to today.

### 2.2 `RadioButton` + `RadioSet`
**Why:** toggle family beyond `Checkbox` (`001-tui.md:184`). Mutually-exclusive
choice is a common form control with no current equivalent.

**Design:** model on `Checkbox` (`checkbox.{h,cpp}` — the simplest
interactive widget). `RadioSet` is a `Vbox`-like container owning exclusion.

**`RadioButton` API:** `text`, `checked` (read-mostly; set via the set),
`fg`/`bg`; signal `toggled`. Glyphs `(•)`/`( )` (ASCII `(*)`/`( )` under
`unicode:false` once Theme lands). Space/Enter + mouse press select (never
*un*select — radio semantics; that's the one behavioral difference from
Checkbox).

**`RadioSet` API:** container; `currentIndex`, read-only `currentValue`
(text of the selected child); signal `changed`. On a child's select,
unchecks siblings, updates `currentIndex`. Up/Down arrows move selection
among children (consume arrows → focus can't escape mid-set, matching the
v0.8 model); Tab leaves the set. Discover children via the visual tree
(filter `qobject_cast<TuiRadioButton*>` over `children()`).

**Effort:** ~1 day (both). **Tests:** PTY — arrow moves selection, exactly
one checked, `changed` fires.

### 2.3 `Switch`
**Why:** listed in the toggle family (`001-tui.md:184`); a horizontal on/off
toggle, ergonomically distinct from `Checkbox`.

**Design:** trivial `Checkbox` variant — same `checked`/`toggled`, different
glyph (`[ ●]`/`[● ]` or `ON`/`OFF`). **Judgement call:** maybe *not* worth a
separate type — could be a `style`/`appearance` enum on `Checkbox`. Decide
when building 2.2; if Checkbox stays thin, add `Switch`, else fold in.

**Effort:** ~0.25 day if separate.

---

## 3. Tier 1 — selection family (builds on List / Popup)

### 3.1 Multi-select `List` — i.e. `SelectionList`
**Why:** named in the `001-tui.md` header note. Current `List` is single-select
strings (`list.h:9–11`); multi-select was explicitly deferred in v0.7
(`001-tui.md:222–225`).

**Decision:** new type `SelectionList` (don't overload `List`'s
single-select contract — `currentIndex`/`accepted` semantics differ).
Subclass or copy from `TuiList` (`list.{h,cpp}`); reuse its scrolling,
`ensureVisible`, mouse/wheel, prefix.

**API:** `model` (`QStringList`), read-only `selectedIndexes`
(`QList<int>`), read-only `selectedItems` (`QStringList`), `currentIndex`
(the cursor, distinct from selection), per-row checkbox glyph
(`[x]`/`[ ]`). Methods `selectAll()`/`clearSelection()`/`toggle(i)`.
Signals: `selectionChanged`. Keys: Space toggles the row at the cursor,
Up/Down move the cursor, Enter = `accepted`. Mouse press toggles a row.

**Note (V4 quirk #10):** `QStringList`/`QList<int>` returned from
`Q_INVOKABLE`/`Q_PROPERTY` is NOT a JS `Array` (`Array.isArray()` false) —
document that callers use `.length`/indexing.

**Effort:** ~1 day (mostly reuse). **Tests:** Space toggles, multi-select
set correct, mouse toggles.

### 3.2 `Select` / `OptionList` (dropdown)
**Why:** collapsed single-choice picker (`001-tui.md:186`). Now cheap because
`Popup` (v0.10) provides the floating overlay.

**Design:** a closed `Select` shows `currentText` + a `▾`. On
Enter/Space/click it opens a `Popup` containing a `List` of options; picking
one sets `currentIndex` and closes. Reuses `Popup`'s focus-save/restore +
modal hit-test.

**API:** `model` (`QStringList`), `currentIndex`, read-only `currentText`,
`placeholder`; signal `activated`. **Constraint:** overlays require a
fullscreen `Screen` (`InlineRegion::overlaysSupported()` is false) — so
`Select` warns + degrades (render closed, no dropdown) under `InlineRegion`,
exactly like `Popup`.

**Open question:** `OptionList` (always-expanded, scrollable option list) is
basically `List` already — probably skip; ship only the collapsed `Select`.

**Effort:** ~1–1.5 days. **Tests:** PTY — open, arrow, Enter selects +
closes, Escape cancels.

---

## 4. Tier 2 — `Tree` (new navigation primitive)

### 4.1 `Tree`
**Why:** headlined in the `001-tui.md` note; the single biggest structural gap.
No hierarchical widget exists. This is a *new navigation/layout primitive*,
not a variant of an existing widget — budget accordingly.

**Model:** keep it host-agnostic and simple. A node is a JS map
`{ label: string, children?: node[], expanded?: bool, data?: any }`; `model`
is the root's `children` (a `QVariantList` of maps). Internally flatten the
visible (expanded) nodes into a render list each layout, carrying depth for
indentation — this reuses `List`'s scroll/cursor machinery over the
flattened list.

**API:** `model` (`QVariantList`), `currentIndex` (into the flattened
visible list), read-only `currentNode` (the map), per-depth indent (default
2), expand/collapse glyphs (`▸`/`▾`; ASCII `+`/`-` under `unicode:false`).
Methods `expand(i)`/`collapse(i)`/`toggle(i)`/`expandAll()`/`collapseAll()`.
Signals: `activated` (Enter on a leaf), `expandedChanged`.

**Keys:** Up/Down move cursor over visible nodes; Right expands (or
descends), Left collapses (or ascends to parent) — the standard tree idiom;
Enter = `activated`. Consume all four arrows (own them; focus can't escape
mid-tree). Mouse: click a row to select, click the glyph to toggle.

**Implementation notes:**
- The flatten-on-expand approach keeps `paint()`/scroll identical in spirit
  to `List` — reuse `ensureVisible`/`m_scrollOffset`.
- `QVariantList` of nested maps round-trips through V4 cleanly (it's how
  `Table.model` already works — see `table` in CLAUDE.md milestone 11).
- Guard against deep/cyclic models (cap recursion depth when flattening).

**Effort:** ~2–3 days (heaviest item here, comparable to `Table`).
**Tests:** PTY — expand/collapse changes visible set, Left/Right navigation,
`activated` on leaf.

### 4.2 `DirectoryTree`
**Why:** the canonical `Tree` use (Textual ships it). A file browser.

**Design:** `Tree` + a filesystem-backed lazy model. **Host-agnostic
concern:** `Tree` stays pure; the FS adapter uses `QDir`/`QFileInfo`. Two
options — (a) a thin `DirectoryTree` subclass in `Tui` using `QDir`
directly (QtCore only, still no QtQuick — acceptable), or (b) leave it
application-side as an example feeding a plain `Tree`. **Lean (b) first**
(an example), promote to a type only if demand appears. Lazy-load children
on first expand (don't stat the whole tree up front).

**Effort:** ~0.5 day as an example; ~1.5 days as a type.

---

## 5. Tier 3 — app-shell widgets (build on Stack)

### 5.1 `Tabs` / `TabbedContent`
**Why:** standard app shell (`001-tui.md:190`). `Stack` (content switcher,
`currentIndex`/`count`) is already the substrate.

**Design:** `Tabs` = a horizontal strip of labels driving a `currentIndex`
(the active tab gets focus/selection styling). `TabbedContent` = `Tabs` +
`Stack` wired together (`Tabs.currentIndex ↔ Stack.currentIndex`), so
`TabbedContent { Tab { title: "..."; <content> } ... }` is the one-element
ergonomic form.

**API:** `Tabs`: `titles` (`QStringList`) or child `Tab` items, `currentIndex`,
signal `activated`. Keys: Left/Right (or Tab when the strip is focused) move
tabs; click selects. `TabbedContent`: default-property children become
tabs+pages.

**Effort:** ~1.5 days. **Tests:** Left/Right switches page, click selects.

### 5.2 `Header` / `Footer`
**Why:** the expected TUI shell — title bar + key-hint bar (`001-tui.md:252`).
Currently left to application code.

**Design:** thin convenience widgets. `Header`: `title` (+ optional clock),
full-width bar. `Footer`: renders key bindings as `key  description` pairs
from a `bindings` model (`[{key, description}]`); pairs naturally with a
future key-binding registry but works standalone now.

**Effort:** ~1 day (both). Low risk, high "looks like a real TUI" payoff.

### 5.3 `Collapsible`
**Why:** disclosure section (`001-tui.md:190`). A titled header that
expands/collapses its single child subtree.

**Design:** `title`, `collapsed` (bool), glyph (`▸`/`▾`). When collapsed,
the child subtree is laid out `display:none` (Yoga) — reuse the
explicit-size-preservation fix from v0.10 (`m_explicitWidthValue/Height`,
CLAUDE.md v0.10 "incidental fix") so a collapsed→expanded round-trip keeps
sizes. Enter/click toggles; signal `toggled`.

**Effort:** ~1 day.

---

## 6. Tier 4 — niche (defer until asked)

Low priority; build on demand. Listed for completeness against the
field survey (`001-tui.md:183–191`).

- **`Rule`** — horizontal/vertical divider line (trivial; could be a
  `Label`-with-fill). ~0.25 day.
- **`Link`** — OSC 8 hyperlink-emitting text (terminal-dependent). Needs an
  ANSI-emitter addition for the OSC 8 sequence. ~0.5 day.
- **`MaskedInput`** — `Input` + a mask pattern. ~0.5–1 day.
- **`Sparkline` / `Gauge` / `Chart`** — data-viz (Ratatui-style). Each
  self-contained `paint()` over a numeric model. ~0.5–1 day each.
- **`RichLog`** — append-only styled scrollback widget (distinct from
  `InlineRegion.log()`). ~1 day.
- **`Markdown` / `Digits` / `Pretty`** — text-rendering niceties; `Markdown`
  is the largest (needs a small MD parser). Defer hardest.

---

## 7. Cross-cutting

- **Theming:** every widget here adds to the hardcoded-attr/glyph inventory
  that `007-tui-themes-styles.md` §"Inventory" tracks (focus `AttrReverse`,
  selection, header weight, glyphs). When adding a widget, **add its glyphs
  and roles to that inventory** so the theme work stays a single source of
  truth. New glyphs (radio `(•)`, tree `▸`, switch `●`) need ASCII
  fallbacks for `unicode:false`.
- **Styled-text wrap** — DONE (2026-10-04): `wrapLines` returns `{start,
  length}` slices of the text, so `Label.spans` are rebased per wrapped line
  (`tests/tui/test-tui-styled-text-wrap.sh`). The TuiQml default skin
  (`lib/tui-qml/Label.qml`) still renders single-line only — no wrap at all,
  spans or not.
- **InlineRegion:** widgets that open overlays (`Select`) inherit `Popup`'s
  fullscreen-only constraint — degrade gracefully, don't `throwError` in
  `componentComplete` (quirk #28).
- **V4 quirks to re-check per widget:** #1 (mirror inherited `Q_ENUM`s like
  `WrapMode`), #3 (signal handlers get only the first arg — read extra state
  off the object), #10 (`QStringList`/`QList` aren't JS Arrays), #13 (don't
  collide `Q_PROPERTY` with same-name `Q_INVOKABLE`).

### 7.1 Selection editing in `Input`

**Status:** not started. Surfaced via `lib/cli-view.qml` set form — editing an
existing field value (e.g. `interval`) can't select-then-replace: Shift+Arrows
move the cursor instead of extending a region, and there is no delete-region.
`Tui.Input` is single-cursor only today.

**Cause:** `keyEvent` (`lib/tui/widgets/input.cpp:224`) reads `e.modifiers` for
`tui::Ctrl` chords only (Ctrl-A/E/B/F/U/K/W — the readline set); **Shift is
ignored**, so `Left`/`Right` (327-332) and `Backspace`/`Delete` (310-326) are
bare single-char ops. State is one `m_cursorPos`; there is no anchor/mark, so a
region cannot be represented. Not a `cli.js` concern — the form only reads
`Input.text`; all editing lives in the widget.

**Workarounds in place now:** Ctrl-U (kill to line start), Ctrl-K (kill to end),
Ctrl-W (delete prev word), Ctrl-A/Ctrl-E (jump ends), Backspace, Insert
(overwrite). To replace a whole value: Ctrl-A Ctrl-K then retype.

**Design (when built):**
- State: `int m_anchorPos` alongside `m_cursorPos`. Region = the span between
  them (inclusive-empty when equal → no selection). Clear the anchor on any
  non-extending movement (plain arrows, click, typing) so selections are
  transient like readline.
- **Shift+Arrows / Shift+Home / Shift+End** extend the region (move cursor, keep
  anchor); plain variants clear it. Requires `keyEvent` to branch on
  `(modifiers & tui::Shift)`.
- **Region ops** short-circuit before the single-char path:
  - `Backspace` with a region → delete it; `Delete` likewise (forward).
  - Ctrl-U / Ctrl-K still kill to line ends; if a region is active, kill the
    region instead (match readline's kill-region semantics, or keep current
    line-kill — decide; line-kill is simpler and already covers whole-value
    replace).
  - A typed char / paste replaces the region (delete + insert at cursor).
- **Clipboard:** optional. Ctrl-W (emacs kill-region) → an internal kill-ring
  (string, last-write-wins); Ctrl-Y yanks it. Terminals give no reliable
  clipboard without OSC 52 (a separate `Link`/OSC-8-adjacent emitter; defer).
  v1 = kill-ring only, no host clipboard.
- **Paint:** render the region inverse (OR-merge `AttrReverse` onto the cells'
  attrs, like the focus/synthetic-cursor merge at `input.cpp:32`/`216`). Respect
  `scrollOffset` so a region wider than the field scrolls correctly.

**Scope/risk:** ~60-80 lines in `input.{h,cpp}` + an inverse-region paint path.
Self-contained — no layout change (paint-only), no new Q_PROPERTY beyond a
read-only `hasSelection` if a host wants it. The same Input backs the REPL line
(`app/qorejs/repl-tui.qml`) and inherits for free. `Mouse` drag-to-select is a
separate follow-up (needs `mousePressEvent`/`mouseMoveEvent` on Input; defer).

**Tests:** PTY-driven `tests/tui/test-tui-input-select.sh` — Shift-Left extends
backward over typed text, Backspace deletes the region (assert remaining text),
Ctrl-W kill-region + Ctrl-Y yanks it back, plain-Left clears the selection.
Inspect-based check that the region cells carry reverse attrs.

## 8. Suggested first milestone (if shipping incrementally)

A "forms & content" milestone that's all Tier 0/1, self-contained, no
overlay/navigation-primitive risk, immediately useful:

1. Wrapping `Label` (`wrap`/`lineCount`) — §2.1
2. `RadioButton` + `RadioSet` — §2.2
3. multi-select `SelectionList` — §3.1

~3 days, each independently testable, none blocked on the theming work
(though all benefit from doing the Tier-1 merge first per §1). `Tree` (§4)
is its own milestone given its size.

## 9. Verification (per widget)
- `cmake --build build -j`; `ldd build/qml/Tui/*.so` shows no QtQuick/Gui.
- `tests/run-tests.sh` green (existing suite unregressed).
- New `tests/tui/test-tui-<name>.sh` passes (inspect for layout/paint,
  PTY for key/mouse).
- New `examples/tui/tui-<name>.qml` runs under both `qorejs` and `qoreml`.
- Default props chosen so a widget with no config renders sanely and the
  pre-existing suite stays byte-identical where it overlaps.
