# Styled text runs (per-character styling in Label / List)

**Status:** Layer 1 (spans primitive) LANDED — `TuiPainter::styledText`,
`Label.spans`, `List.highlightRanges`/`highlightFg`/`highlightBg`/
`highlightAttrs`; `examples/tui/tui-fuzzy-finder.qml` rewired off the per-char
hack; `tests/tui/test-tui-styled-text.sh`. Layer 2 (BBCode markup) LANDED —
`Label.markup` compiles to `text`+`spans` on assignment; see below.
`tests/tui/test-tui-styled-text-markup.sh`.

## Motivation

`List`/`Label` paint one `fg`/`bg`/`attrs` per row (`list.cpp::paint`,
`label.cpp::paint` call `p->text(...)` once per line). So highlighting a
*sub-range* of a string — e.g. the matched characters of a fuzzy search, an
`ERROR` token in a log line, a diff hunk — is impossible without exploding the
string into one `Label` per glyph. `examples/tui/tui-fuzzy-finder.qml`
demonstrates the gap (the per-char `Hbox { Repeater { Label } }` hack on its
highlight row): fzf / Claude-Code search bold the matched chars in *every* row,
which qorejs currently can't.

## Two layers (settled in design dialogue)

The primitive the widgets need is **styled spans (data)**; a **markup string
(text)** is optional sugar that *compiles to* spans. Computed styling (fuzzy
match → matched indices) wants the data API directly; a markup string would
force splicing tags back into the text just searched. So build spans first;
markup is a later, separable layer.

### Layer 1 — spans primitive (THIS work)

A span overrides the `tui::Style` triple over a character range, in UTF-16
index space (aligns with JS string indexing — what a JS scorer's `indexOf`
produces; QString is also UTF-16). Resolution: start from the base style per
character, then each span sets `fg`/`bg` when `>= 0` and ORs in `attrs`.

- **`TuiPainter::styledText(col, row, s, base, spans)`** — the shared
  run-emitter (C++ only, not `Q_INVOKABLE`). Resolves a per-UTF-16-index style,
  then emits maximal runs of identical style via `putString`, advancing the
  cell column by *display* width (wide glyphs stay aligned; never split a
  surrogate pair). One home for the logic, next to `putString`.
- **`Label.spans`** — `QVariantList` of `{ start, length, fg?, bg?, attrs? }`.
  Honored in the non-wrap fast path (the finder's case); with `wrap: true`
  spans are currently ignored (offsets-across-wrapped-lines is a TODO).
- **`List.highlightRanges`** (+ `highlightFg`/`highlightBg`/`highlightAttrs`) —
  per-row arrays of matched character positions, index-aligned to `model`.
  Each row's positions become length-1 spans drawn with the highlight style,
  overlaid on the row's base (so a matched char shows on the selected row too).
  Style colors are `0xRRGGBB` / `-1`, attrs via the existing `Tui.Attr.*`
  singleton (`Bold|Underline|…`).

Example wiring: `examples/tui/tui-fuzzy-finder.qml` drops the `Hbox`/`Repeater`
hack and feeds `matches[i].idx` straight into `List.highlightRanges`.

### Layer 2 — BBCode markup string (LANDED)

Implemented as `Label.markup` (`lib/tui/widgets/label.{h,cpp}`): a `QString`
property whose setter runs `parseMarkup()` **once on assignment**, producing
the stripped `text` + a `QVariantList` of spans, then delegates to the existing
`setText` + `setSpans`. Paint/measure stay untouched — they read `m_text` +
`m_spans`, so Layer 2 is pure input sugar over Layer 1. The TuiQml default skin
needs no changes: it already reads `host.text` + `host.spans`, both of which
`markup` populates (verified under `qoreml`).

Semantics refinements beyond the sketch below:
- **Nesting composes** via a saved-style stack — `[b][fg=#FF0000]hi[/b][/fg]`
  compiles to one span `{0,2, fg=red, Bold}`. Runs equal to the base style are
  omitted, so all-plain markup yields an empty span list (byte-identical paint).
- **Close tags pop leniently** (any `[/x]` or `[/]` pops the innermost), but a
  close with nothing open **passes through verbatim** (so `[/note]` in a log
  line doesn't silently vanish). `[[` → literal `[`; unknown tags verbatim.

For *authored* static text (a help line with one bold word, a colored log
token), add an inline tag string that compiles down to Layer-1 spans. Decision
from the design dialogue: **BBCode-style tags**, not HTML (its real parser is
`QTextDocument` in QtGui, which the Tui plugin deliberately does not link) and
not Markdown (no color, which is the whole point).

Sketch:

```
[b]bold[/b] [dim]…[/dim] [i]…[/i] [u]…[/u] [rev]…[/rev]
[fg=#RRGGBB]…[/fg]  [bg=#RRGGBB]…[/bg]   ( [/] pops the innermost )
```

- ~40 lines, pure `QString` (host-agnostic — runs under `qoreml`).
- A `Label.markup` (or `format: Label.BBCode`) seam parses the string **once on
  assignment** into the same `spans` list (paint stays hot-path clean — parse
  in the setter, cache the resolved spans; mirror how `Label` caches measure).
- `[fg=#RRGGBB]` mirrors the existing `0xRRGGBB` convention; `[b]/[dim]/[i]/
  [u]/[rev]` map 1:1 onto `CellAttr`.
- Escaping: `[[` → literal `[`. Unknown tags pass through verbatim.
- Wrap interaction inherits Layer-1's open question (span offsets across
  wrapped lines).

## Verification

- `cmake --build build -j`; `ldd build/qml/Tui/*.so` shows no QtQuick/Gui.
- `tests/run-tests.sh` green (existing suite byte-identical where it overlaps —
  default `spans: []` / `highlightRanges: []` must not change any current paint).
- `examples/tui/tui-fuzzy-finder.qml` highlights matched chars in every row,
  under both `qorejs` and `qoreml`.
- New `tests/tui/test_tui_styled_text.sh` (PTY or paint inspect): a `Label`
  with a mid-string span and a `List` with `highlightRanges` render the
  expected per-cell colors; wide-glyph alignment holds.

## V4 quirks in scope

- #10 (`QVariantList`/`QStringList` from invokables aren't JS Arrays) — parse
  `spans`/`highlightRanges` by `.length`/index, not `Array.isArray`.
- #1 — `Attr` enum already mirrored on the `TuiAttr` singleton; reuse it.
