# TUI Theming & Skins — design

Status: **Tier-1 (Painter merge) + Tier-3 (Theme palette, color + glyph)
DONE**; Tier-2 (Skins) design-only (see "Implementation progress" below). Tracks
`plans/tui.md` §7.3 ("Theming /
styling DSL — prototype in real `.qml`, see what feels least bad").
Terminology: we use **Skin** (not "Style") for swappable widget
*implementations*.

## Implementation progress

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
| **2. Skin** | swappable widget *implementations* (how a `Button` is built, drawn, *and behaves*) | **C++ or QML** | yes (tree-walk) |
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

**Consequence:** the current C++ widget set becomes the **default Skin**;
**TuiQml** (the existing pure-QML Label/Hbox/Vbox/Button experiment) becomes an
**alternate Skin** and the reference proof that a skin is authorable in pure
QML. This reframes the "TuiQml is validation, not a migration mandate" note
([[project_tuiqml_experiment]]): it's *not* "rewrite widgets in QML" — it's
"the base is paint-capable, and C++ and QML are co-equal ways to author a skin."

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
for now). Two parts: how you *write* an override (P1), how you *select* it (P2).

### No templates — the base widget IS the contract (hard constraint)
We do NOT author per-widget template types (QtQuick's `T.Button` ceremony).
QtQuick needs an abstract template because its base control has no visuals; OUR
base widget is **concrete and fully working** (the Tier-1 merge gives it its own
paint/measure). So the base type (`BaseButton`) *is* the contract — `text`,
`clicked`, focus/key behavior, default draw — and **a skin's widget is just a
subclass overriding some seams**. The contract is "subclass the base," nothing
more. This is a user requirement: no template authoring.

### P1 — the override mechanism (writing a skin's widget)
Per item type, a *few* overridable **seams** (visual AND behavioral) with
working defaults, chosen per type (a Button's seams ≠ a List's). One mechanism,
two languages:
- **C++ skin:** subclass the base, override the seam virtuals; `Base::seam(...)`
  for super.
- **QML skin:** subclass the base; the seam's default C++ impl dispatches to a
  QML-supplied function/property (QML can't override a C++ virtual) — the
  **bridge**. Super via an exposed `seamBase()` callable.
- **Draw + measure are a pair** (a new look usually changes intrinsic size).
- **Granularity per type** is the judgement call that keeps it from QtQuick's
  "do it all"; covers behavioral hooks (key/click) too.

### P2 — resolution: two resolvers over one Skin definition
A **Skin** is one explicit object: a `name → impl-type` map (impl = C++ type or
QML component) + `base:` for skin-on-skin inheritance (unlisted widgets fall
back, like Theme's cascade). The SAME Skin objects feed two resolvers; ship the
first now, add the second later without disturbing it:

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

Plus `borderStyle` enum (Single/Double/Rounded/Thick/Ascii/None) and `unicode`
bool (auto from `$LANG`/`$LC_ALL`; false ⇒ ASCII border + glyphs). **Note:**
`borderStyle` straddles Theme vs Skin (it's shape, but pairs with a palette) —
open question whether it lives in Theme, Skin, or both with Skin winning.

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
- **Skins (Tiers 1+2)** — staged:
  1. **Tier-1 merge**, spiked on Label (Painter→TuiItem; prove no regression).
     *DONE — spike (commit `d957896`) + rollout to all remaining widgets
     complete; see "Implementation progress" at the top.*
  2. **Base widgets become concrete skinnable types** (default skin); define
     each type's seams (P1) + the C++/QML bridge. TuiQml = reference alt skin.
  3. **Skin object** (`name → impl-type` map + `base:`).
  4. **Per-document resolver** (load-time type resolution) — covers the
     live-editor. Ships first of the two resolvers.
  5. **Per-subtree resolver** (opt-in proxy element) — later, reuses the same
     Skin objects; no rework of 1–4.
- Shared core (concrete base widgets = no templates; one explicit Skin object)
  is built once and serves both resolvers — so "per-doc first, subtree later"
  needs no architectural change.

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
