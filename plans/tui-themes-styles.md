# TUI Theming & Skins — design

Status: **Tier-1 (Painter merge) + Tier-3 (Theme palette, color + glyph)
DONE; Tier-2 steps 2–4 (fold `Paintable` → `Item`, QML widget ports incl.
Input/TextEdit, theme-aware QML widgets + cursor) DONE — every visual widget
now exists in both QML (default skin) and C++ (perf skin); step 5 (the `Skin`
object + `resolveSkin()` tree-walk) DONE.** Steps 6–7 (the resolver) were
investigated and the model **pivoted to the appearance-swap design** (a skin
swaps a widget's *appearance*, not the whole widget) after three spikes ruled
out the original replacement/load-time design — **see "Appearance-swap pivot"
below; it SUPERSEDES the replacement-based Tier-2 P1/P2 and the "Glyphs vs Skin
boundary" framing further down.** The appearance-swap **incremental rollout
DONE** — all 9 visual leaf widgets
(Label/Button/Checkbox/Progress/Spinner/List/Table/Input/TextEdit), orchestration
in the `TuiItem` base. **The theming & skins line is feature-complete**; what
remains is the v0.11 release wrap (version bump, Buildroot, roadmap flip, tag)
and the sub-cell-precision backlog item below. User docs:
`docs/tui/11-theming.md` + `docs/tui/12-skins.md`.
Tracks `plans/tui.md` §7.3 ("Theming /
styling DSL — prototype in real `.qml`, see what feels least bad").
Terminology: we use **Skin** (not "Style") for swappable widget
*implementations* (more precisely: swappable widget **appearances**).

## Implementation progress

- **Appearance-swap pivot (Tier-2 steps 6–7) — DECIDED, validated on Button, build
  pending.** Investigating the step-6 resolver collapsed the original
  replacement/load-time design and reshaped what a *skin* is. Three spikes:

  1. **Load-time token-remap is impossible** here. QML binds an element token
     (`Button {}`) to a *type* in a compile phase that runs **before any object
     exists** (no tree, no skin reachable). The only hooks into that phase —
     `QQmlFileSelector`, `QQmlAbstractUrlInterceptor`, import path/qmldir —
     resolve a name to a **file or C++ type**, never to the step-5 `Skin`'s
     **in-memory `Component`**. Doing it anyway needs QtQuick's folder-of-QML +
     file-selector ceremony this design explicitly drops. ⇒ any consumer of the
     `Skin` map is necessarily a runtime (post-instantiation) tree operation.

  2. **Replacement is not binding-faithful.** Instantiating the skin Component
     and transplanting the author's state/children onto it (Repeater splice
     idiom) works *mechanically* — value-copied props + reparented children,
     suite green — BUT a live binding is **lost**: `QQmlAnyBinding::takeFrom(
     author.text)` + `installOn(skin.text)` leaves the target **empty**, because
     a classic QML binding's target object is **baked in at creation**
     (`installOn` asserts `targetObject == target`); it cannot be moved. Author
     `on<Signal>` handlers (connections on the discarded object) are lost too.
     ⇒ **the authored object must stay canonical** — you cannot replace what
     bindings/handlers target.

  3. **Appearance-swap (DECIDED).** The authored widget is the **one canonical object**
     (state + behavior + bindings + handlers, never replaced). Skinning swaps
     only its **appearance = paint + measure**, which lives in an **internal
     child item** that reads the host (legal: the appearance binds `host.text`,
     a *new* binding sourcing the host, injected like Repeater injects `index`).
     This also makes widgets **composable** (`Button { Spinner {} }`): the Yoga
     *measure-func XOR children* rule is resolved the QtQuick way — intrinsic
     content (the text) becomes an internal child **leaf** carrying the measure,
     so the widget is a paint+container that also holds author children (in flow,
     or absolute-overlaid via explicit `x`/`y`). **Boundary:** an appearance-swap skin
     changes how a widget **draws / sizes / arranges** (and the chrome it paints),
     NOT what **sub-objects it is recomposed from** (recomposition would be the
     replacement model → binding-hostile). The step-5 `Skin` (`name → Component`
     map) is **reused unchanged** — reinterpreted as a map to *appearance*
     Components, not replacement widgets.

  - **SPIKE-3 — appearance-swap validated on Button** (original spike, superseded by
    the incremental rollout below). Proved the canonical-host + appearance-delegate
    pattern on Button: binding-faithful (`text:` tracks live mutation), composable
    (`[ Go ]X`), skin-swap (`<<Hi>>`), handler/mouse-faithful. Key rules
    discovered: the internal appearance child must be mouse-transparent
    (`setMouseEnabled("off")`); the host shrink-wraps its appearance child so
    byte-identity is free.

  - **Incremental rollout — DONE** (all 9 visual widgets).
    Strategy (i) chosen: keep each C++ `paint()` as the default look; engage the
    appearance-delegate path only when a widget has children or a skin in scope —
    childless no-skin widgets keep today's exact fast path (zero overhead).

    Each widget has **two code paths**:
    - **Fast path** (no skin, no author children): the widget retains its Yoga
      measure func and inline `paint()` override, byte-identical to the pre-skin
      era. `componentComplete()` is a no-op.
    - **Delegate path** (skin in scope or author children): the widget drops its
      measure func, becomes a `flexDirection: Row` container, and an internal
      appearance child is created — the skin's QML `Component` (injected `host`
      context property via `beginCreate`) or a C++ default (`TuiXxxAppearance`,
      a no-`Q_OBJECT` `TuiItem` subclass with its own measure func + paint reading
      `m_host`). The host's `paint()` early-returns; the appearance child handles
      all drawing and sizing.

    **Rolled out (incremental pattern):**
    - [x] **Label** — simplest leaf: text measure + single `painter->text()`.
    - [x] **Button** — the reference implementation; validates skin-swap,
          composability, binding-faithfulness, mouse transparency.
    - [x] **Checkbox** — adds `checked` state read by the appearance's toggle
          glyph paint.
    - [x] **Progress** — fixed 10×1 measure; the appearance reads `value()`,
          `filledChar()`, `emptyChar()`, `showPercent()` from the host.
    - [x] **Spinner** — the host owns the timer and `m_frameIndex`; the
          appearance reads `style()`, `frameIndex()`, `fg()`/`bg()` to paint the
          current frame. `frameIndex()` promoted to a public getter.

    **Rolled out (state-rich widgets):**
    - [x] **List** — selection state (`currentIndex`, scroll offset, `prefix`),
          keyboard nav; appearance reads `scrollOffset()`/`prefixIsExplicit()`.
    - [x] **Table** — columns/header/selection, multi-state paint; appearance
          reads `colDef*()`/`separatorWidth()`/`scrollOffset()`.
    - [x] **Input** — cursor position, text editing state; the appearance fills
          via `flexGrow` (no measure func) and reads `scrollOffset()`. The host's
          `cursorInfo()`/`mousePressEvent()` offset by the appearance child's
          rect (`m_appearance->x()/width()/y()`) so the hardware cursor and
          click-to-position track the delegate's geometry.
    - [x] **TextEdit** — multi-line cursor, scroll, overwrite mode; appearance
          measures to widest line × line count and reads `scrollOffset()`.

    **Not applicable (no paint → no appearance swap needed):**
    Hbox, Vbox, Grid, Stack (layout containers); ScrollView, Canvas (viewport
    containers with private buffers — different pattern).

    **Infrastructure added for the rollout:**
    - `m_internal` flag on `TuiItem` + `isInternal()`/`setInternal()`: an
      internal child is hidden from the QML `children` list property (filtered
      `childCountCb`/`childAtCb`) but visible to all C++ engine internals
      (`childCount()`/`childAt()` → `m_children`, used by layout, paint, focus,
      mouse dispatch). Solved the open question "should internals be hidden from
      `children`" — yes; Stack iterates `children[i]` and would hide/show the
      appearance child if it leaked.
    - `authorChildCount()`/`authorChildAt()`: filtered accessors skipping
      internals.
    - **All orchestration lives in the `TuiItem` base** (no per-widget
      boilerplate). A skinnable widget overrides just `skinRoleName()` (the Skin
      component key) and `createDefaultAppearance()` (its C++ default look), plus
      its `*Appearance` class. Base `componentComplete()` does the rest:
      `appearanceWanted()` (skin resolves OR author children) →
      `engageContainerLayout()` (drop measure func + `flexDirection: Row`)
      *before* `syncYogaChildren()`, then `setupAppearance()` at the end
      (`instantiateSkinAppearance()` for a QML skin Component, else the C++
      default) → `markAppearanceDirty()` (guarded by `YGNodeHasMeasureFunc` — a
      `flexGrow` appearance like Input has no measure func and must not be marked
      dirty, which Yoga asserts against). **Why the measure-func drop must
      precede the sync:** author children are already in `m_children` when
      `TuiItem::componentComplete()` runs; `syncYogaChildren()` inserts them into
      Yoga, which rejects children on a measured node.
    - `prepareComplete()` virtual on `TuiItem` remains as an extra hook (called
      after `engageContainerLayout()` but before `syncYogaChildren()`), default
      no-op; no widget currently needs it but it is the seam for special init.

    **Test:** `tests/tui/test_tui_skin_modelb_spike.sh` (+ fixture
    `tests/tui/fixtures/spike_modelb_button.qml`) — asserts binding-faithfulness
    (`text:` tracks live mutation), composability (author `Label` beside chrome),
    skin-swap (`<<Hi>>`), and internal-child hiding (`children.length === 1`,
    `children[0].text === "X"`). Full suite green; `ldd` clean.

  - **Resolved (rollout complete):** the appearance child is mouse-transparent
    (`setMouseEnabled("off")`) and not focusable/Tab-reachable — focus/keys
    target the canonical host. Widgets with extra paint state expose host getters
    the appearance reads (List/Table: `scrollOffset()`/`prefixIsExplicit()`/
    `colDef*()`; Input/TextEdit: `scrollOffset()`). The hardware text cursor
    stays a host concern: Input/TextEdit `cursorInfo()` offsets by the appearance
    child's rect, and the synthetic painted-cursor fallback (read-modify-write
    the painter can't express) lives in the C++ default appearance's `paint()`.
    Clip viewports (ScrollView/Canvas) remain a different, non-appearance-swap pattern.
    **Tests:** `test_tui_skin_modelb_widgets.sh` (all 9 resolve a custom skin),
    `_compose.sh` (author children + internal-child hiding on the state-rich
    four), `_cursor.sh` (PTY: skinned Input/TextEdit hardware cursor).

- **Skin object (Tier-2 step 5) — DONE.** The keystone of the Skins tier: a
  first-class, runtime-resolvable `Skin` = a `widget-name → implementation-
  Component` map with `base:` skin-on-skin inheritance. Until now the QML
  default skin and the C++ perf skin were selectable only by which URI a
  document imported; `Skin` makes that choice an object both later resolvers
  consume. `TuiSkin` (`src/tui/tui_skin.{h,cpp}`, QML `Skin`) is an instantiable,
  non-visual `QObject` modeled on `TuiTheme`: `name`, `base` (`TuiSkin*`),
  `components` (a `QVariantMap` assigned whole as a JS map, values are
  `QQmlComponent*` — an inline `Component {}` *is* one), one `changed()` signal,
  and `Q_INVOKABLE QQmlComponent* resolve(name)` walking the `base` chain
  (self-reference guarded). `TuiItem` gained a `theme`-parallel `skin` property
  (`setSkin` connects `changed → scheduleRender`) and `Q_INVOKABLE
  resolveSkin(name)` — the shared lookup that walks self→ancestors for the
  nearest skinned item, then delegates to its `resolve()`; `nullptr` when no
  skin is in scope (so no-skin apps are untouched). The default skin instance is
  authored in QML in the `TuiQml` module (`src/tui_qml/DefaultSkin.qml`) to keep
  the dependency direction `TuiQml → Tui` — a `Skin` mapping all 12 widget names
  to `Component { <TuiQml widget> {} }` (sibling types, resolved implicitly;
  `Skin` qualified from `Tui` to dodge the C++ widget name clash). No swap
  mechanism here — instantiation/selection is steps 6 (per-document load-time
  resolver) and 7 (per-subtree proxy), both consumers of `resolveSkin()`. The
  C++ "perf skin" needs no artifact: bare `Tui.*` types, or a `Skin` pointing an
  entry at a `Component { <Tui widget> {} }`. Test `tests/tui/test_tui_skin.qml`
  (no PTY — pure resolution: mapped-component createObject identity, base-chain
  fallback, unmapped → null, tree-walk nearest-wins + no-skin → null, all 12
  default names resolve). Suite green (132 tests); `ldd` clean on both modules.

- **Port ✓-ready widgets to QML (Tier-2 step 3) — DONE.** The TuiQml
  module graduated from a 4-widget proof (Label/Hbox/Vbox/Button) to the seed of
  the default skin. Added pure-QML `Checkbox`/`Progress`/`Spinner`/`Stack`/
  `List`/`Table` (`src/tui_qml/*.qml`, wired into the `qt_add_qml_module`
  QML_FILES), each subclassing the base `Item` and reaching **render parity**
  with its C++ twin — verified by `tests/tui/test_tui_qml_widgets2.sh` (+ fixture
  `tui_qml_widgets2.qml`), which stacks each QML widget directly above its `Tui`
  C++ widget with identical props and asserts byte-identical `inspect()` rows
  (Stack checked behaviorally: `count` + child `visible` flip). Full `tests/tui`
  suite green; `ldd` on both modules clean (no QtQuick/QtGui).
  - **One small C++ touch was required** (the step-3 "no new C++" estimate was
    slightly optimistic): timer-/async-driven QML widgets need to request a
    repaint with no input event to piggy-back on. Exposed `requestRender()` /
    `requestLayout()` as `Q_INVOKABLE` forwarders on `TuiItem` (parallel to the
    existing `acceptKey()` — surfacing the protected `scheduleRender()`/
    `scheduleLayout()` to QML, not new logic). Spinner's Timer and Progress's
    `onValueChanged` call `requestRender()`; Stack calls `requestLayout()`.
  - **`flexWrap` property added to `TuiItem`** — the one engine primitive
    identified as a step-3 dependency. `flexWrap: true` on any `Item` enables
    `YGWrapWrap` (the Yoga flag the C++ Grid uses). Verified by
    `fixtures/tui_flexwrap.qml`.
  - **Grid stays C++.** On review, Grid is a layout container (no visual
    rendering) with imperative per-child Yoga calls (`applyChildBasis` →
    `YGNodeStyleSetFlexBasisPercent`), not a skinning target — it doesn't need
    QML authoring the way paint-facing widgets do.
  - **Input/TextEdit ported to QML — DONE.** `src/tui_qml/Input.qml` +
    `TextEdit.qml` reach render + behavior parity with their C++ twins
    (`tests/tui/test_tui_qml_input.sh` asserts byte-identical `inspect()` rows;
    `test_tui_qml_input_type.sh` is a PTY test: typing updates `text`, Enter
    fires `accepted()`, and the focused widget drives the real hardware cursor).
    Two prerequisite primitives were surfaced on `TuiItem` (the established
    "expose an existing C++-only mechanism to QML" pattern, like `flexWrap`):
    (a) a **settable `acceptsTab`** property (base `acceptsTab()` returns
    `m_acceptsTab`; the C++ `TextEdit` override → `true` still wins) so a QML
    `TextEdit` can claim Tab; (b) the hardware-cursor base props added in step 4
    were **renamed `cursorCol`/`cursorRow` → `cursorScreenCol`/`cursorScreenRow`**
    (kept `cursorShape`) to free the `cursorRow`/`cursorCol` names for
    `TextEdit`'s text-caret API (line/column in characters, ≠ screen cells). The
    QML ports use the base cursor props for the real terminal cursor instead of
    a synthetic painted cell — see the known limitation below. Example:
    `examples/tui/tui-qml-text.qml`.
    - **Known limitation:** inside a `clipsChildren` viewport
      (ScrollView/Canvas) `hardwareCursorActive()` is false and the C++ widgets
      fall back to a synthetic painted-cursor cell (a buffer read-modify-write
      the painter can't express). The QML ports can't replicate that RMW, so a
      QML text widget inside a clipping viewport shows no cursor (a genuine fix
      would need a painter "invert cell" op — out of scope).
    - **ScrollView/Canvas** — the viewport/clip surface was extracted into
      `TuiViewport` (commit `b3286b6`); the QML port remains future work.

- **Theme-aware QML widgets + cursorInfo (Tier-2 step 4) — DONE.** The C++
  theme resolvers were exposed to QML via 12 `Q_INVOKABLE` bridge methods on
  `TuiItem`: 5 style resolvers (`resolveRole`/`resolveThemed`/`resolveFocus`/
  `resolveSecondary`/`resolveMuted`) returning `{fg,bg,attrs}` QVariantMaps from
  role-name strings, and 6 glyph resolvers (`resolvedButtonOpen`/`Close`,
  `resolvedToggleOn`/`Off`, `resolvedMarker`, `resolvedScrollbarThumb`).
  `unicodeGlyphs()` promoted to `Q_INVOKABLE`. All 7 visual QML widgets
  (`Label`/`Button`/`Checkbox`/`Progress`/`Spinner`/`List`/`Table`) now resolve
  theme roles and glyph presets instead of raw `fg`/`bg` + hardcoded attrs —
  matching the C++ widget paint pattern exactly. No-theme apps render
  identically to before (resolvers return defaults when no `Theme` is in scope).
  `cursorCol`/`cursorRow`/`cursorShape` Q_PROPERTY on `TuiItem` allow QML
  widgets to drive the hardware text cursor (base `cursorInfo()` returns these
  when explicitly set); C++ widgets that override `cursorInfo()` are unaffected.
  Tests: `tests/tui/test_tui_qml_themed.sh` (QML widgets pick up theme colors),
  `tests/tui/test_tui_cursor_info.sh` (declarative cursor drives hardware
  cursor). Full suite green (131/131); `ldd` clean.
  - **Stack note:** a cross-document `Component.onCompleted` fires *after* the
    outer host's, and its `requestLayout()` defers — so a test that constructs
    and inspects in the same tick sees the pre-hide state. Real (running) apps
    settle on the next render; the parity fixture asserts after a 100ms Timer.

- **Fold `Paintable` → `Item` (Tier-2 step 2) — DONE.** The symmetric other
  half of the Tier-1 merge: Tier-1 lifted *paint* into `TuiItem`, this lifts
  *measure + layout-props*. `contentWidth`/`contentHeight` + the self-measure
  Yoga func and the five flex props (`flexDirection`/`spacing`/`padding`/
  `justifyContent`/`alignItems`) moved from `TuiPaintable` down into `TuiItem`;
  `src/tui/tui_paintable.{h,cpp}` deleted (removed from `CMakeLists.txt`). The
  single concrete QML widget base is now `Item` — `Item { property string text;
  onPaintRequested: … }` is the QtQuick mental model. Two flags keep unstyled
  items / existing C++ widgets byte-identical: `updateMeasureFunc()` no-ops
  unless `m_usesContentMeasure` (set only when `contentWidth/Height ≥ 0`), so it
  never clears the measure funcs that Label/Button/Checkbox/etc. install in
  their constructors; `applyFlexStyle()` runs in `componentComplete()` only if
  `m_flexConfigured`, and *before* the border-padding block so a bordered item's
  1-cell ring still wins (the C++ `Hbox`/`Vbox`/`Grid` re-apply their own styles
  after `TuiItem::componentComplete()`, unaffected). `src/tui_qml/{Label,Hbox,
  Vbox,Button}.qml` now subclass `Item` instead of `Paintable`. Full `tests/tui`
  suite green (incl. the four TuiQml tests: widgets/nav/mouse/consume); `ldd`
  unaffected. Next: step 3 — port the ✓-ready widgets to QML as the default skin.

- **Glyph layer (Theme extension) — DONE.** The chrome-character sibling of the
  color palette. `tui::Glyph` (Border/Button/Toggle/Scrollbar/Marker) added to
  `tui_style.h`; the concrete preset tables live in `tui_glyphs.{h,cpp}` as pure
  functions (`borderGlyphs`/`buttonOpen`/`buttonClose`/`toggleOn`/`toggleOff`/
  `scrollbarThumb`/`marker` + `detectUnicodeFromEnv`), mapping a preset NAME +
  the resolved `unicode` flag to chars — every preset preserves its role's column
  footprint, so a glyph swap is repaint-only (no relayout). `BorderGlyphs` (the
  6 box chars) moved to a top-level `tui::` struct in `cell_buffer.h` and
  `CellBuffer::drawBorder` takes one (default = single-line). `Theme` gained five
  string preset props (`borderStyle`/`buttonStyle`/`toggleStyle`/`scrollbarStyle`/
  `markerStyle`, "" = unset) + a tri-state `unicode` (`QVariant`: null = cascade
  then auto-detect from `$LANG`/`$LC_ALL`; explicit false = ASCII everywhere).
  `TuiItem` gained the cascade resolvers `glyphPreset(Glyph)` / `unicodeGlyphs()`
  (same self→ancestor walk + `inherit:false` cut-off as `roleStyle`) and
  `resolvedBorderGlyphs()`. Wiring: border in `paintTree` (`tui_screen_base.cpp`),
  toggle in `checkbox.cpp`, delimiters in `button.cpp`, thumb in `scrollview.cpp`,
  marker in `list.cpp` (only when `prefix` isn't explicitly set — tracked by
  `m_prefixExplicit`; all markers are 1-cell so `prefixCellWidth` is unchanged).
  No-glyph-theme apps render exactly as before (defaults = the historical
  hardcoded chars). Example `examples/tui/tui-glyphs.qml` (live preset cycling +
  unicode toggle). Test `tests/tui/test_tui_glyphs.sh` (+ fixture) asserts each
  preset's chars land in the grid and the `unicode:false`/`inherit:false`
  subtree falls back to ASCII. **Not yet a glyph role:** spinner frame sets and
  Progress `filledChar`/`emptyChar` stay per-instance properties (see Inventory).

- **Tier-3 (Theme) — DONE.** The color/attribute palette shipped (the
  self-contained, "ships first" layer). `tui_style.h` holds the host-agnostic
  value types: `tui::Role` (Base/Accent/Focus/Selection/Header/Muted/Border)
  and the `Style` triple (`fg`/`bg` = `0xRRGGBB`, -1 = unset; `attrs` =
  CellAttr bitfield). `Theme` (`tui_theme.{h,cpp}`, QML `Theme`) is an
  instantiable non-visual `QObject`: one `QVariantMap` prop per role (assigned
  whole as a JS map, dodging the Q_GADGET quirk), a `name` that pre-loads a
  built-in palette (`dark`/`light`/`nord`/`dracula`/`gruvbox`/`catppuccin`,
  static tables in `tui_theme.cpp`), an `inherit` flag, and a single `changed()`
  signal. `TuiItem` gained a `theme` property (connects `changed → scheduleRender`)
  and the resolver: `roleStyle(role)` walks self→ancestors filling still-unset
  fg/bg and OR-merging attrs, stopping at an `inherit:false` theme; `themed(role,
  fg,bg,attrs)` overlays explicit widget props; `focusStyle(s)` overlays the
  Focus role (falling back to the historical `AttrReverse` when undefined).
  Every widget `paint()` now resolves its role(s) instead of reading raw
  `m_fg/m_bg`: Label/Button/Checkbox/Input/TextEdit/Spinner → Base (+ Focus,
  Muted placeholder); Progress → Accent fill + Muted track; List/Table →
  Base + Selection + Focus, Table header → Header (Bold fallback); ScrollView
  thumb → Muted; item borders (`paintTree`) → Border role. No-theme apps render
  identically to before (all roles unset ⇒ -1/0). `Tui.Attr` singleton mirrors
  `tui::CellAttr` for `attrs: Tui.Attr.Bold | …` in QML. Host-agnostic preserved
  (`ldd` clean). Test `tests/tui/test_tui_theme.sh` (+ fixture) asserts nord
  base/header/selection colors in the emitted truecolor SGR, explicit override,
  and `inherit:false` isolation. Example `examples/tui/tui-theme.qml` (live
  palette swap + scoped subtree override). **Deferred to a follow-up:** glyph
  roles (see "Glyph layer — resolved design" below).

- **Tier-1 spike — DONE** (commit `d957896`, "lift the Painter draw surface
  into TuiItem"). `TuiPainter` extracted to `src/tui/tui_painter.{h,cpp}`;
  `TuiItem` now owns a shared `m_painter`, a `paintRequested(TuiPainter*)`
  signal, a protected `beginPaint(buf)` helper, and a base `paint()` that
  retargets the painter and emits `paintRequested`. `TuiPaintable` dropped its
  duplicate painter/signal/`paint()` override. **Label** is the proven
  reference: its `paint()` draws via `beginPaint(buf)->text(0,0,...)` —
  cell-identical to the old direct-`CellBuffer` path (asserted by
  `tests/tui/test_tui_qml_widgets.sh`). Full suite green; `ldd` clean.

- **Tier-1 rollout — DONE.** Every C++ widget's `paint(CellBuffer&, ColorTier)`
  now draws through `beginPaint(buf)` instead of poking
  `CellBuffer`/`putString`/`setCell` directly. The `TuiPainter` API is
  `text(col,row,s,fg,bg,attrs)` / `cell(col,row,ch,fg,bg,attrs)` /
  `fill(ch,fg,bg,attrs)` / `width()` / `height()` — all item-local coords,
  auto-offset to `x()/y()` and clipped to `width()/height()` (manual `x()+`/
  `maxCol` clipping dropped). Full suite green after each; `ldd` clean.

  Straightforward (plain leaf/row painters):
  - [x] `button.cpp` · [x] `checkbox.cpp` · [x] `input.cpp` ·
        [x] `progress.cpp` · [x] `list.cpp` · [x] `spinner.cpp` ·
        [x] `table.cpp` · [x] `textedit.cpp`

  Virtual surfaces with their own buffer-local space:
  - [x] `scrollview.cpp` — content still renders into the private `CellBuffer`
        and is blitted; only the scrollbar thumb (a screen-buffer cell at the
        item rect) was routed through `beginPaint`.
  - [x] `canvas.cpp` — **unchanged.** It only renders children into its own
        content buffer and blits; no screen-buffer poke exists, and the
        imperative `-1 → ColorDefault` contract is preserved.

  Notes from the rollout:
  - **Synthetic text cursors** (Input/TextEdit, drawn when
    `hardwareCursorActive()` is false) are a read-modify-write
    (`cellAt` → flip attrs → `setCell`) the painter API can't express, so they
    stay poking `buf` at absolute coords. Background fill + text go through the
    painter.
  - **Per-column clipping** (`table.cpp`) was lost when dropping `putString`'s
    `colClip`, so a `clipToCells(s, maxCells)` helper pre-truncates each column
    value/header before handing it to the painter (which only clips to the item
    rect).
  - The base `paint()` zero-size guard exists, but widgets keep their own
    early-returns (empty text, empty model, etc.).

## Motivation

The TUI widget set (v0.9) has **no theming** and **only ad-hoc per-instance
styling**, and most non-color appearance (focus highlight, header weight,
borders, glyphs) is **hardcoded in C++** (see Inventory). We want a coherent
way to define an app's look in one place, with **per-subtree** overrides — the
live-editor needs the `PreviewPane` to look different from the editor chrome,
and to let the editor restyle the previewed source *without editing it*.

## The layered model (the spine of this design)

Three orthogonal, composable tiers — mirroring web's base element → component
style → design tokens, but split the way we actually want:

| Tier | What it owns | Authored as | Scoped per subtree? |
|---|---|---|---|
| **1. `TuiItem` (+ Painter)** | the universal *paintable* base + behavior | C++ | — |
| **2. Skin** | swappable widget *implementations* (how a `Button` is built, drawn, *and behaves*) | **QML default, C++ perf skin** | yes (tree-walk) |
| **3. Theme** | the color/attribute *palette* a skin reads while drawing | QML element | yes (tree-walk) |

They compose: a **Skin** decides *shape/implementation*; while drawing it reads
**Theme** roles for *color*. Swap skin and palette independently. Both resolve
by walking up the item tree (CSS-by-DOM-position), nearest ancestor wins — the
per-subtree scoping QtQuick Controls cannot do.

---

## Tier 1 — Unified paintable base (the enabling merge)

Today `Paintable` (`tui_paintable.*`) is a privileged *leaf*: it has the
`TuiPainter` draw surface + `paintRequested(TuiPainter*)` signal + a Yoga
measure func, while every C++ widget instead hardcodes
`paint(CellBuffer&, ColorTier)`. That asymmetry is the *only* reason "C++
widget" and "QML widget" feel like different species.

**Merge the Painter capability up into `TuiItem`:**
- Pull the `TuiPainter` surface, `paintRequested`, and the self-measure hook
  into `TuiItem`. Every item becomes drawable, uniformly.
- `TuiItem::paint()` default = emit `paintRequested` (so a **QML** subclass
  draws via `onPaintRequested`). A **C++** subclass overrides the draw and uses
  the same `TuiPainter` directly.
- A "widget" becomes just *base + a draw + behavior*, subclassable in either
  language, inheriting a working item and overriding only the draw — no
  template/delegate ceremony.

**Consequence (revised — see Tier 2 for the decided shape):** the base is now
paint-capable, so C++ and QML are co-equal ways to author a widget. Tier 2
makes **QML the default skin** and keeps the **current C++ widget set as the
co-equal perf skin** (the reverse of this section's original guess). **TuiQml**
(the existing pure-QML Label/Hbox/Vbox/Button experiment) is the reference proof
and the seed of that default skin. This reframes the "TuiQml is validation, not
a migration mandate" note ([[project_tuiqml_experiment]]): it graduates from
validation to *the default authoring path*.

**Cost / risks:** every C++ widget's `paint(CellBuffer&, ColorTier)` is
rewritten to draw through `TuiPainter` (mechanical but touches all of them);
re-validate Yoga's "a node has a measure func XOR children" rule now that *any*
item could self-size (Paintable already solves this — installs the measure func
only for a sized leaf, drops it when children appear; lift that logic too).

**Suggested spike:** pull Painter into `TuiItem`, redraw ONE C++ widget (Label)
through it, prove no regression in `tests/tui`, before touching the rest.

---

## Tier 2 — Skins (converged design)

**Behavior travels with visual** — an override changes how a widget *looks* AND
*acts*. A **Skin** = "a scoped set of widget implementations" (lossy name, kept
for now). Two parts: how you *write* a widget impl (P1), how you *select* it (P2).

### The pivot: QML is the default skin; C++ is the co-equal perf skin
**Decided (this is the spine of Tier 2).** With Tier-1 done, every `TuiItem` is
already paint-capable, so authoring a widget in QML vs C++ is no longer a
species difference. We therefore make **QML the default authoring language for
the widget set** and keep the **existing C++ widgets as a co-equal "perf skin"**
(nothing deleted; the green suite stays green). The frontier between the two
languages is *where things become visual*: **C++ owns the engine** (item tree,
Yoga layout, focus, key/mouse dispatch, the cell buffer, raw stdin/RawMode/
SIGWINCH, the paint *surface*, clip/viewport, hardware-cursor plumbing, the
wcwidth measure primitive, and the theme/glyph *resolver*); **QML owns the
widgets** (what is actually drawn, plus the behavior that travels with it).

Boundary rule: C++ is **mechanism** (route a key to the focused item); QML is
**policy + visual** (`List`: Down ⇒ `currentIndex++`, and how a row paints).

> **SUPERSEDED (P1 + P2 below).** This whole-widget-replacement framing was
> ruled out by SPIKE-2 (a live binding cannot be moved to a replacement object).
> The shipping model is the **appearance-swap** design (a skin swaps a widget's
> *appearance*, not the widget) — see "Appearance-swap pivot" at the top of
> "Implementation progress". The
> step-5 `Skin` map survives; "replace the type / instantiate the impl" does not.
> P1/P2 are kept below as the rationale for why we pivoted.

### P1 — the override mechanism: whole-widget authorship (no seam bridge)
**The seam/bridge ceremony is deleted.** It only ever existed to let QML
*partially* override a *C++* widget's virtuals (mixed authorship of one widget).
We don't need it, because each widget is authored **wholly in one language**:
- **QML widget (default):** subclass the base `Item` and add widget-ness —
  `onPaintRequested` for the draw, `onKeyPressed`/`acceptKey()` and
  `mousePressEvent` for behavior, `contentWidth/Height` for self-size. No
  virtual-override problem: QML isn't overriding a C++ widget, it *is* the widget.
- **C++ widget (perf escape hatch):** subclass the base and override
  `paint(CellBuffer&)` via `beginPaint(buf)`. Same base, same contract.

These are **co-equal** (the Tier-1 merge made `Item::paint()` virtual with both
draw paths). So a widget can be either language, whole, and the resolver below
doesn't care which. "Leave some C++ mechanisms / drop a widget to C++ if perf
bites later" falls out for free — point the resolver at the C++ type.

No templates: our base `Item` is concrete and fully working, so the base type
*is* the contract (`text`, `clicked`, focus/key behavior, default draw) — a
widget is just "subclass the base," in either language.

### Fold: `Paintable` → `Item` (the enabling refactor)
Post-Tier-1, `Paintable` adds only two things over `Item`, *neither of which is
painting* (paint went universal): `contentWidth/Height` + the Yoga measure func
(install-for-sized-leaf, drop-on-children), and the QML-exposed flex props
(`flexDirection/spacing/padding/justifyContent/alignItems`). The name is now a
misnomer. **Fold both down into `TuiItem` and delete `Paintable`** — the
symmetric other half of Tier-1 (which lifted *paint*; this lifts *measure +
layout-props*). Result: the single concrete QML widget base is just `Item`
(already `QML_NAMED_ELEMENT(Item)`); a widget author writes
`Item { property string text; onPaintRequested: … }` — the QtQuick mental model.

### Object hierarchy (target end-state) — C++ vs QML

**C++ engine core (below the visual frontier — always C++):**
```
QObject
├── Item              [C++]  ← Paintable folded in: tree, Yoga layout,
│   │                         self-measure + flex props, focus, key/mouse
│   │                         dispatch, paint surface, theme/glyph resolve,
│   │                         clip, cursor plumbing
│   ├── ScreenBase    [C++, abstract]  raw mode, stdin, SIGWINCH, render loop,
│   │   │                              focus traversal, overlay/mouse dispatch
│   │   ├── Screen        [C++]  alt-screen root
│   │   └── InlineRegion  [C++]  inline root + scrollback log
│   ├── Popup         [C++]  overlay/modal mechanics (live on ScreenBase)
│   └── Repeater      [C++]  structural: QQmlComponent delegate instancing
├── Theme             [C++]  palette/glyph value-holder (non-visual)
├── Render            [C++]  textWidth (wcwidth), cellAt, diff
├── Tui (attached)    [C++]  fillWidth/margins/alignSelf/…
└── MouseEvent / Attr / Key / Mod   [C++]  event + enum singletons
```

**Widget layer — default = QML, perf skin = C++ (each subclasses `Item`):**
```
Item
├── Label / Button / Checkbox / Progress / Spinner / List / Table
│                       default [QML]  · perf [C++]   ✓ ported
├── Hbox / Vbox / Stack            [QML]              ✓ ported
├── Grid                         [C++ stays]           layout container (not visual)
├── Input / TextEdit   default [QML]  · perf [C++]   ✓ ported
└── ScrollView / Canvas            [C++ → QML]        viewport extracted (TuiViewport)
```

**The two gating C++ primitives (the only genuinely-new C++ work):**
1. **Viewport / clip surface** — extract the private-`CellBuffer` + `blit` +
   `contentScrollX/Y` machinery out of `ScrollView`/`Canvas` into a composable
   C++ primitive a QML widget can wrap. Unblocks QML `ScrollView`/`Canvas`.
   *DONE — extracted into `TuiViewport` (commit `b3286b6`); QML port still
   future work.*
2. **Hardware cursor as settable properties on `Item`** — the C++-only
   `cursorInfo()` virtual was a write-only dead end for QML. *DONE — settable
   `cursorScreenCol`/`cursorScreenRow`/`cursorShape` (the base `cursorInfo()`
   returns them when set), plus a settable `acceptsTab`. Unblocked the QML
   `Input`/`TextEdit` ports (now done — see "Implementation progress").*

Everything else needs **no new C++**: the base already exposes paint, key
(`keyPressed`/`acceptKey`), mouse (`mousePressEvent`), focus, and theme resolve.

### P2 — resolution: two resolvers over one Skin definition
A **Skin** is one explicit object: a `name → impl-type` map (impl = QML
component *or* C++ type) + `base:` for skin-on-skin inheritance (unlisted
widgets fall back, like Theme's cascade). The default skin maps every widget to
its QML component; pointing an entry at the C++ type is the perf escape hatch.
The SAME Skin objects feed two resolvers; ship the first now, add the second
later without disturbing it:

- **Per-document (now): load-time type resolution — no proxy, no template.** A
  document loaded under a skin's context has `Button {}` resolve *at load* to
  that skin's `BaseButton` subclass — one object, zero per-widget overhead. The
  editor loads the preview source under skin S → its `Button`s become S's,
  source untouched. Mechanism: the loader controls type resolution (import
  context / `QQmlFileSelector` / url-interceptor — the family QtQuick uses for
  global style selection, scoped to one load). "No proxy" but real loader
  plumbing, close to the engine's resolution system. (Ironically *more*
  framework-level than the proxy, which is pure userland.)
- **Per-subtree (later): proxy — opt-in.** An explicit element walks to the
  nearest `skin:` ancestor at `componentComplete`, instantiates the impl, and
  freezes (resolve once; no live re-skin). Pure userland. Needs its OWN element
  — you can't retro-swap an already load-resolved `Button {}` per inner subtree
  — so it does not reuse the bare `Button {}` token.

### Relation to QtQuick Controls (why we keep converging on it)
The proxy path *is* Controls' architecture (contract + style-subclass +
delegate-instantiation). We change exactly TWO things: **selection scope** —
Controls selects globally at load via imports; we select per-load (per-doc) or
per-tree at runtime (per-subtree) — and we **drop the template ceremony**
because our base is concrete. That's the whole delta.

---

## Tier 3 — Theme (the color/attribute layer) — DETAILED & ready

This tier is self-contained (paint-only) and can ship first. A skin reads these
roles while it draws.

### Core value type — a Style triple
`Style = { fg: int = -1, bg: int = -1, attrs: int = 0 }`. `fg`/`bg` are
`0xRRGGBB` (-1 = role/terminal default); `attrs` is a bitfield of `Tui.Attr`
(Bold=1, Dim=2, Italic=4, Underline=8, Reverse=16 — mirrors `tui::CellAttr` in
`render/cell_buffer.h`). In QML a plain JS map, assigned whole (avoids the
Q_GADGET mutation-persistence quirk).

### Roles (each a Style)
| Role | Drives | Replaces hardcoded |
|---|---|---|
| `base` | default fg/bg of content (Label, Button, Input, Checkbox, rows) | scattered `m_fg/m_bg` |
| `accent` | Progress fill, emphasis | — |
| `focus` | focused-widget highlight | universal `AttrReverse` |
| `selection` | List/Table selected row | `selectedFg/Bg` + reverse |
| `header` | Table header row | `AttrBold` (`table.cpp:150,152`) |
| `muted` | placeholder, progress empty track, scrollbar thumb | scattered `AttrDim` |
| `border` | item borders | `borderFg/Bg` |

Plus `borderStyle` (Single/Double/Rounded/Thick/Ascii/None) and `unicode`
bool (auto from `$LANG`/`$LC_ALL`; false ⇒ ASCII border + glyphs). **Resolved:**
`borderStyle` lives in **Theme** — it shipped as the `Border` glyph role (one of
the five glyph presets, `m_glyphs[Glyph::Border]`), cascading through the same
tree-walk as the color roles. It changes the box-drawing char *set* but
preserves the column footprint (a glyph-tier, repaint-only change), so it
belongs with the palette, not the structural Skin tier.

### Hierarchical scoping + intention
`Theme` is an **instantiable, non-visual element**; every item has a `theme`
property; resolution walks up the tree (nearest themed ancestor wins). Two
composition axes:
1. **Intra-theme:** `name: "nord"` pre-loads a complete built-in, then explicit
   roles override.
2. **Inter-theme** via a per-theme `inherit` flag: `true` *(default)* =
   per-field cascade (unset role keeps walking up); `false` = isolated (unset →
   terminal default; a hermetic preview). Only matters for *partial* themes.

Static default theme = all roles unset ⇒ apps with no theme render exactly as
today (keeps the suite green).

### Resolution (per widget, per role, at paint)
explicit widget prop (≥0/non-empty) → tree-walk `roleStyle(role)` (each themed
ancestor's `inherit` decides whether to continue) → terminal default. Attrs
merge (explicit OR resolved).

### Built-in palettes
`dark`, `light`, `nord`, `dracula`, `gruvbox`, `catppuccin` — static data tables
in `tui_theme.cpp` (role → Style), each with a `dark` hint.

### Mechanics
- `Theme` = instantiable `QML_ELEMENT` (`TuiTheme : QObject`): role JS-map
  props, `name`, `inherit`, `changed()`. (Color roles only; glyph roles are a
  planned extension — see "Glyph layer" below.)
- `theme` = `TuiItem` property (`TuiTheme*`); `setTheme` connects
  `theme.changed → this.scheduleRender` (context = item).
- `Tui.Attr` = tiny `QML_SINGLETON` mirroring `tui::CellAttr`, registered like
  `Tui.Key`/`Tui.Mod` (`input/tui_keys.h`).
- Host-agnostic preserved (`QObject`+`QJSValue`+QtQml only). Leave
  `Paintable`/`Canvas` imperative `-1 → ColorDefault` contract intact.

---

## Prior art (how the field does it)

| Framework | Core value | Central theme? | Widget skinning |
|---|---|---|---|
| **Textual** (Python) | TCSS rules | Yes — `Theme` + `$`-variables, runtime swap | CSS selectors (one rule does color+box) |
| **Ratatui** (Rust) | `Style{fg,bg,modifiers}` merged | `ratatui-themes` crate (Nord/Dracula/…) | none (immediate-mode) |
| **Lipgloss** (Go) | `Style` = color **and** box, composable | no | none |
| **Ink** (React) | props per component | no | React composition |
| **QtQuick Controls** | — | per-control props | **template/style**: control = `T.Button` API; style = `background`+`contentItem` delegates; folder-of-QML, app-global selection |

Takeaways shaping us: style-triple + named palette are the universal color
primitives (→ Tier 3). Selectors are Textual-only; skip. QtQuick's template/
style is the only true "swap the implementation" model — but it's "do it all",
its base-on-base is murky, and selection is **app-global** (the wall). Our Skin
tier keeps the swap, drops the template ceremony (plain subclass-from-base), and
adds **per-subtree** scoping.

## Inventory — what's hardcoded today (the skin/theme targets)
- **Text attrs:** header `AttrBold` (`table.cpp:150,152`); focus `AttrReverse`
  on every focusable widget (`button.cpp:58`, `checkbox.cpp:66`,
  `list.cpp:141`, `table.cpp:171`); text cursor reverse/underline
  (`input.cpp:100`, `textedit.cpp:197`); placeholder/empty/scrollbar `AttrDim`
  (`input.cpp:84`, `progress.cpp:87`, `scrollview.cpp:162`).
  → *All resolved by Theme color roles (shipped).*
- **Borders:** box set in `CellBuffer::drawBorder` (`cell_buffer.cpp`). Border
  *color* via the `border` role and border *glyphs* via the `border` glyph role
  (both shipped — `drawBorder` takes a `tui::BorderGlyphs`).
- **Glyphs:** checkbox `[✓]`/`[ ]`, button `[` `]`, scrollbar `▐`, list prefix
  `>`, spinner frame sets (`spinner.cpp:15-27`).
  → *checkbox/button/scrollbar/marker resolved by the Toggle/Button/Scrollbar/
  Marker glyph roles (shipped). Spinner stays a special case (its per-instance
  `style` property already selects among hardcoded frame sets).*
- **Colors:** per-widget `fg`/`bg`/`selectedFg/Bg`/`headerFg/Bg`/`borderFg/Bg`
  ints (-1 = default), all per-instance.
  → *Resolved by Theme color roles (shipped).*

## Sequencing
- **Theme (Tier 3)** is self-contained and ships independently — concrete,
  paint-only. *DONE — color/attribute roles + built-in palettes AND the glyph
  layer (`borderStyle`/`buttonStyle`/`toggleStyle`/`scrollbarStyle`/`markerStyle`
  + `unicode` fallback) wired through every widget. See "Implementation
  progress" at the top.*
- **Skins (Tiers 1+2)** — staged (QML = default skin, C++ = co-equal perf skin;
  no seam bridge — see Tier 2):
  1. **Tier-1 merge**, spiked on Label (Painter→TuiItem; prove no regression).
     *DONE — spike (commit `d957896`) + rollout to all remaining widgets
     complete; see "Implementation progress" at the top.*
  2. **Fold `Paintable` → `Item`**: lift `contentWidth/Height` + measure func +
     flex props down into `TuiItem`, delete `Paintable`. The single concrete
     widget base becomes `Item`. *DONE — see "Implementation progress" at the
     top; suite green, `ldd` clean.*
  3. **Port the ✓-ready widgets to QML** as the default skin (Label, Button,
     Checkbox, Progress, Spinner, List, Table, Hbox, Vbox, Stack). C++
     versions retained as the perf skin. TuiQml is the seed. *DONE —
     all visual widgets ported at render parity; Grid stays C++ (layout
     container, not visual). `flexWrap` added to `TuiItem` as a building
     block. See "Implementation progress" at the top.*
  4. **Surface the remaining gating C++ primitives + port the ⚠ widgets
     (Input/TextEdit) to QML.** *DONE* — settable `cursorScreenCol/Row`/
     `cursorShape` (renamed from `cursorCol/Row`) + settable `acceptsTab` on
     `TuiItem`; `src/tui_qml/{Input,TextEdit}.qml` at parity. See "Implementation
     progress" at the top. (Viewport/clip surface extracted into `TuiViewport`
     in commit `b3286b6`; QML ScrollView/Canvas remains future work.)
  5. **Skin object** (`name → impl-type` map + `base:`); default maps every
     widget to its QML component, C++ type = the perf escape hatch. *DONE —
     `Skin` element + tree-walk `resolveSkin()` + `DefaultSkin`; see
     "Implementation progress" at the top.*
  6. **Per-document resolver** (load-time type resolution) — covers the
     live-editor. Ships first of the two resolvers.
  7. **Per-subtree resolver** (opt-in proxy element) — later, reuses the same
     Skin objects; no rework of 1–6.
- Shared core (concrete base widget = no templates; one explicit Skin object) is
  built once and serves both resolvers — so "per-doc first, subtree later" needs
  no architectural change.

## Verification (when implemented)
- Build `tui_module`; `ldd build/qml/Tui/*.so` shows no QtQuick/Gui.
- Theme (color roles): role colors/attrs land on unstyled widgets; explicit
  prop overrides; focus/header attrs from theme; scoped subtree + `inherit`
  true/false cascade; no-theme ⇒ identical to today. *DONE — verified by
  `tests/tui/test_tui_theme.sh`.*
- Glyph layer: glyph roles swap chars without changing widths; `unicode:false`
  forces ASCII fallback across all roles; no-glyph-theme ⇒ identical to today.
  *DONE — verified by `tests/tui/test_tui_glyphs.sh`.*
- Skin spike: Label redrawn through `TuiPainter` is cell-identical to the old
  `paint(CellBuffer&)`; full `tests/tui` green (esp. Canvas/Paintable contract).

---

## Glyph layer — resolved design (Theme extension)

**Status:** DONE (shipped as a `Theme` extension — same cascade, resolver, and
per-subtree scoping; see "Implementation progress" at the top). The design below
is preserved as the rationale. Note: the implementation models the `border`
glyph role as the classic 6 box chars (corners + 1 horizontal + 1 vertical),
not the table's notional 8 — both top/bottom and left/right share a glyph in
every shipped preset.

### Three theming tiers

The full theming model has three tiers, each preserving an additional invariant:

| Tier | May change | Must preserve | Pipeline cost |
|------|-----------|---------------|---------------|
| **Color** (shipped) | fg / bg / attrs | char, width, layout, behavior | repaint |
| **Glyph** (planned) | + the char (`ch`) | **width/footprint**, layout, behavior | repaint |
| **Skin** (future) | + measure, + handlers | nothing | relayout + repaint + rebind |

Color and Glyph are siblings — two cheap, cascadable palettes that only
trigger repaint. Skin is the structural tier that invalidates layout.

### Glyph roles

Five roles, each controlling a small set of 1-cell-wide characters. Named
presets swap the whole set; the `unicode` auto-flag (from `$LANG`/`$LC_ALL`)
forces ASCII fallback across all five simultaneously (the glyph analog of
color-tier downsampling).

| Role | Glyphs it controls | Unicode default | ASCII fallback | Example presets |
|------|-------------------|----------------|----------------|----------------|
| `border` | 8 box-drawing chars (4 corners + 2 horizontals + 2 verticals) | `┌─┐│└┘` | `+-+\|` | single / double / rounded / thick / ascii / none |
| `button` | left + right delimiter strings | `[` `]` | `[` `]` | brackets / angles (`<` `>`) / arrows (`❮` `❯`) / guillemets (`«` `»`) |
| `toggle` | on + off indicator strings | `[✓]` `[ ]` | `[x]` `[ ]` | brackets / circles (`◉`/`◯`) / boxes (`☑`/`☐`) |
| `scrollbar` | thumb char | `▐` | `\|` | half-block / full-block (`█`) / pipe |
| `marker` | selection prefix | `>` | `>` (already ASCII) | chevron / arrow (`→`) / star (`*`) |

**Why these five and no more:**
- `border` is the only glyph shared across all items (any `TuiItem` can have
  `border: true`) — inherently an item-level concept.
- `button` and `toggle` are two distinct delimiter roles: button delimiters
  frame *content* (the label text), toggle delimiters frame *state* (on/off).
  They happen to both be `[` `]` today, but they'd diverge naturally (e.g.
  `< OK >` for buttons, `◉`/`◯` for toggle).
- `scrollbar` is a standalone position indicator.
- `marker` is the list's selection pointer.
- Spinner is **not** a glyph role — it already has a per-instance `style`
  property selecting among frame sets (dots/line/box/star). Changing spinner
  glyphs is a widget property, not a palette concern.
- Progress `filledChar`/`emptyChar` are **not** glyph roles — they're
  per-instance content, already exposed as properties, and the chars don't
  change with unicode/ASCII (they're app content, not chrome).

### Glyphs vs Skin boundary

A glyph substitution is only a glyph-tier change if it **preserves the column
footprint** (1 cell in → 1 cell out). The moment a substitution wants a wider
char (e.g. a 2-cell emoji checkbox), it changes the measure → forces reflow →
it is a Skin change by definition. The framework can enforce width-preservation
on glyph-tier substitutions.

### How it extends Theme

Same `Theme` element, same tree-walk resolver, same `inherit`/`name`/`changed()`
mechanics. Color roles and glyph roles coexist in one cascade. A built-in
palette (`name: "nord"`) ships both its color table and its glyph choices; an
explicit glyph role overrides just the glyphs (per field), same as color roles
work today.

### `unicode` auto-detection

A `unicode` property on `Theme` (default: auto from `$LANG`/`$LC_ALL`). When
false, forces the ASCII fallback column for all five glyph roles regardless
of what the palette says — the glyph analog of the existing color-tier
downsampling (`Mono`/`Ansi16`/`Ansi256`/`Truecolor`). Independent of color
tier: you can have truecolor + ASCII glyphs on a capable terminal that lacks
a Unicode locale.

### Sub-cell precision (Progress, scrollbar thumb) — DONE

`Progress` fills at eighth-of-a-cell granularity: `full = floor(value*w)`,
`eighths = round((value*w - full)*8)`, and the boundary cell renders the
matching left block (`▏▎▍▌▋▊▉` via `tui::leftBlock()`). The scrollbar thumb is
proportional (length tracks the visible fraction) and positioned at **half-cell**
precision with the symmetric half-blocks `▀▄█`.

Shipped **auto-on** rather than as the originally-planned `subCell` opt-in:
sub-cell engages whenever `unicodeGlyphs()` is true (and, for Progress, the fill
char is the default block `█`), degrading to the whole-cell `round()` path
otherwise — partial blocks have no width-preserving ASCII fallback, so this is a
render-mode decision, not a glyph role. The scrollbar `full-block`/`pipe` glyph
presets stay explicit whole-cell opt-outs.

**Key constraint discovered:** Unicode has a full *lower*-eighth block set but
**no upper-eighth set** (only `▔`). A thumb fills both a top and a bottom cell,
so eighth precision is unreachable for the top edge — hence the scrollbar lands
at half-cell (2×), while Progress (fills left→right, one edge) gets full eighth
(8×) precision. Implementation: `src/tui/widgets/progress.cpp` (shared `fillBar`
helper, both paint paths) + `src/tui_qml/Progress.qml` twin +
`src/tui/widgets/scrollview.cpp`. Tests: `tests/tui/test_tui_subcell.sh`.
