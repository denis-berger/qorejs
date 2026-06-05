# TUI Theming & Skins — design

Status: **design / discussion**, with **Tier-1 in progress** (see
"Implementation progress" below). Tracks `plans/tui.md` §7.3 ("Theming /
styling DSL — prototype in real `.qml`, see what feels least bad").
Terminology: we use **Skin** (not "Style") for swappable widget
*implementations*.

## Implementation progress

- **Tier-1 spike — DONE** (commit `d957896`, "lift the Painter draw surface
  into TuiItem"). `TuiPainter` extracted to `src/tui/tui_painter.{h,cpp}`;
  `TuiItem` now owns a shared `m_painter`, a `paintRequested(TuiPainter*)`
  signal, a protected `beginPaint(buf)` helper, and a base `paint()` that
  retargets the painter and emits `paintRequested`. `TuiPaintable` dropped its
  duplicate painter/signal/`paint()` override. **Label** is the proven
  reference: its `paint()` draws via `beginPaint(buf)->text(0,0,...)` —
  cell-identical to the old direct-`CellBuffer` path (asserted by
  `tests/tui/test_tui_qml_widgets.sh`). Full suite green; `ldd` clean.

- **Tier-1 rollout — NEXT (this is the task to pick up).** Rewrite each
  remaining C++ widget's `paint(CellBuffer&, ColorTier)` to draw through
  `beginPaint(buf)` instead of poking `CellBuffer`/`putString`/`setCell`
  directly. **Use `src/tui/widgets/label.cpp` as the worked example.** Do them
  one at a time; after each, build (`cmake --build build -j`) + run
  `QT_QPA_PLATFORM=offscreen bash tests/run_tests.sh` and confirm green before
  the next. The `TuiPainter` API is `text(col,row,s,fg,bg,attrs)` /
  `cell(col,row,ch,fg,bg,attrs)` / `fill(ch,fg,bg,attrs)` / `width()` /
  `height()` — all item-local coords, auto-offset to `x()/y()` and clipped to
  `width()/height()` (so existing manual `x()+`/`maxCol` clipping is dropped).

  Straightforward (plain leaf/row painters):
  - [ ] `button.cpp` · [ ] `checkbox.cpp` · [ ] `input.cpp` ·
        [ ] `progress.cpp` · [ ] `list.cpp` · [ ] `spinner.cpp` ·
        [ ] `table.cpp` · [ ] `textedit.cpp`

  Care needed — virtual surfaces with their own buffer-local space; do these
  LAST and review individually (do NOT blindly swap to `beginPaint`, which
  targets the screen buffer at `x()/y()`):
  - [ ] `scrollview.cpp` (private `CellBuffer`, `clipsChildren`, scroll offset)
  - [ ] `canvas.cpp` (isolated render region; the plan's "leave Canvas
        imperative `-1 → ColorDefault` contract intact" note applies — it may
        keep drawing into its own buffer rather than via the shared painter)

  Watch for: per-widget synthetic cursor cells (Input/TextEdit paint a reverse/
  underline cursor when `hardwareCursorActive()` is false — preserve the attr);
  wide-char clipping (painter's `text()` already clips at `m_ox+m_w`); the
  zero-size guard now lives in the base `paint()` but widgets keep their own
  early-returns (empty text, etc.). Verify no QtQuick/Gui via `ldd
  build/qml/Tui/*.so` at the end. Hand the finished diff to `/code-review`.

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
  props, `name`, `borderStyle`, `unicode`, `inherit`, `apply()`, `changed()`.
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
- **Borders:** single-line hardcoded in `CellBuffer::drawBorder`
  (`cell_buffer.cpp:101`).
- **Glyphs:** checkbox `[✓]`/`[ ]` (`checkbox.cpp:70`), scrollbar `▐`
  (`scrollview.cpp:162`), spinner frame sets (`spinner.cpp`).
- **Colors:** per-widget `fg`/`bg`/`selectedFg/Bg`/`headerFg/Bg`/`borderFg/Bg`
  ints (-1 = default), all per-instance.

## Sequencing
- **Theme (Tier 3)** is self-contained and ships independently — concrete,
  paint-only, design ready above.
- **Skins (Tiers 1+2)** — staged:
  1. **Tier-1 merge**, spiked on Label (Painter→TuiItem; prove no regression).
     *Spike DONE (commit `d957896`); rollout to remaining widgets is the next
     task — see "Implementation progress" at the top for the checklist.*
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
- Theme: role colors/attrs land on unstyled widgets; explicit prop overrides;
  focus/header attrs from theme; `borderStyle` swaps glyphs; `unicode:false`
  ASCII fallback; scoped subtree + `inherit` true/false cascade; no-theme ⇒
  identical to today.
- Skin spike: Label redrawn through `TuiPainter` is cell-identical to the old
  `paint(CellBuffer&)`; full `tests/tui` green (esp. Canvas/Paintable contract).
