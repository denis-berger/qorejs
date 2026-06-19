# TUI Scaling: Big Text & Sub-cell Rendering — design

Status: **design / discussion**. No code yet.

## Origin & framing

Started from "can a TUI element render at 2×/3× its size when the terminal
is large enough / the font is zoomed out, for a crisper UI?". Untangling that
revealed two orthogonal problems:

1. **Layout scale** — bigger boxes / more padding / more spacing when more
   cells are available. This is *just responsive layout* and is already mostly
   served by the existing Yoga machinery (`fillWidth`, preferred/min/max,
   margins). Not this plan.
2. **Glyph/pixel scale** — actually finer or larger drawing than one
   character per cell. The terminal cell is atomic: the app cannot make a
   glyph render larger within the normal text stream. The two in-grid ways to
   get "bigger" / "finer" than one character per cell are:
   - **§1 composed glyphs (FIGlet)** — build each big letter out of an N-row
     block of ordinary characters. Discrete sizes, perfectly portable, free
     colored cells; short strings only. → **`BigText {}`** widget.
   - **§2 sub-cell bitmaps** — pack a small bitmap into each cell using Unicode
     block / braille characters, gaining *resolution* at the cost of color.
     → **`BlockCanvas {}`** widget.

This plan covers **both §1 and §2** — the two pure-cell, no-dependency ways to
escape the one-glyph-per-cell limit. They are complementary: `BigText` for
oversized *labels/headings/numbers*, `BlockCanvas` for a higher-res *drawing
surface* (sparklines, charts, small images).

There is a third approach, **§3 continuous-scale real text** (rasterize a TTF,
down-map onto braille/half-blocks). It is **out of scope here**: it needs a
bundled rasterizer (stb_truetype / FreeType) + a braille-font capability probe,
and it *builds on* the §2 `BlockCanvas` as its output target. Tracked as a
future follow-up once §2 exists.

Non-goals / explicitly out:
- Terminal graphics protocols (sixel / kitty / iTerm2). Real pixels, but they
  fight the cell-based `emitDiff`, need a rasterizer, pull QtGui or a bundled
  lib, and break the "runs on the embedded/serial console" contract. Not here,
  maybe a far-future detected opt-in backend.
- §3 font→braille raster — separate follow-up plan (see above).

---

# Part A — `BigText {}` (FIGlet composition, §1)

## What it is

Each big letter is drawn from an N-row × variable-width block of ordinary
characters; rendering a string concatenates the blocks horizontally with
overlap ("smushing"). The output is just cells, so it reuses the existing
`blit` path and every output cell carries normal fg/bg/attrs (free gradients,
reverse-video titles, etc.). No resolution is gained — each "pixel" of the big
letter *is* a full cell. "Scale 2×/3×" = pick a taller font, not a continuous
multiplier.

## FIGfont format (reference)

A `.flf` file is plain text: a header line, comment lines, then per-character
art. Header fields that matter:
- **hardblank** char (e.g. `$`) — prints as a space but blocks smushing, so a
  real space inside a glyph survives kerning.
- **height** — every glyph is exactly this many rows (this is the "size").
- **baseline**, **max width**.
- **old layout** (legacy int) + **full layout** bitmask — the smushing rules.

Glyphs are stored ASCII order from 32 (space); each glyph row ends with one
`@`, the glyph's final row with `@@`. After the required set come a few extras
(umlauts) then optional code-tagged characters.

**Smushing** (the visual charm): adjacent glyphs overlap by up to one column
where they fit. Per glyph pair, compute the max overlap `k` such that for
*every* row the rightmost `k` cols of the left glyph and leftmost `k` cols of
the right merge without collision; "merge" is decided by the layout bitmask
rules (equal-char, underscore-yields, hierarchy, opposite-pair, big-X,
hardblank, and the always-on blank/space-yields = kerning). Take the minimum
allowable overlap across all rows and merge there. → per-string width is not
fixed ("Hi" packs tighter than "WW").

## Proposed shape

```
BigText {
    text: "STATUS"
    font: "standard"        // resource name; ship small (~4) / standard (~6) / big (~8)
    fg: <color>
    bg: <color>
    // smush: true          // allow disabling → fixed full-width layout
}
```

- A `FigFont` loader parses header + glyph blocks into something like
  `QHash<uint, QStringList>` keyed by codepoint; fonts shipped as Qt
  resources inside the `Tui` module (`:/fonts/*.flf`), a small curated set.
- A layout pass produces a `height × totalWidth` char grid for `text`
  (applying smushing); hardblanks → space on output.
- Widget: self-measuring leaf — Yoga measure func returns
  `(laidOutWidth, font.height)` so it sizes to content (mirror how
  `Paintable`/`TextEdit` install a measure func; drop it if children appear —
  but `BigText` is a leaf, so always installed). `paint()` blits the grid via
  `beginPaint(buf)` (the `TuiPainter` path all widgets now use), applying the
  widget fg/bg/attrs to every non-blank cell.
- Only sane for short strings (titles, a clock, a big number, a logo). Document
  that; no wrapping.

## Caveats

- Glyphs use only ASCII / box-drawing chars → **maximally portable** (serial
  console, VT220, tmux). This is the safe big-text path and a natural fallback
  for §3.
- Each size is a separate font file; no continuous zoom.
- Font licensing: ship only fonts with redistributable licenses (the classic
  FIGlet fonts are fine; check each).

---

# Part B — `BlockCanvas {}` (sub-cell bitmaps, §2)

## What "sub-cell block" means

A single terminal cell carries one glyph + an **fg** and a **bg** color
(see `src/tui/render/cell-buffer.h`: `Cell{ch, fg, bg, attrs}`,
`ColorDefault = 0xFF000000`). We exploit that by choosing a Unicode glyph
whose dot pattern represents a small bitmap *inside* the cell, gaining
resolution at the cost of color fidelity. The families, densest-useful-first:

| Family     | Sub-grid | Colors per cell        | Notes |
|------------|----------|------------------------|-------|
| `half`     | 1×2      | **2** (fg=top, bg=bot) | truecolor both pixels — the workhorse for images |
| `quadrant` | 2×2      | 1 (fg dots on bg)      | square pixels, 1-bit |
| `sextant`  | 2×3      | 1 (fg on bg)           | Unicode 13; check terminal font |
| `braille`  | 2×4      | 1 (fg on bg)           | densest (8 dots/cell), 1-bit; charts/shapes |

Key asymmetry: `half` is the only **truecolor** family (two independently
colored pixels via fg/bg), but only 1×2. `braille` is densest (2×4=8) but
strictly monochrome per cell. Pixel aspect ratio differs per family, so the
canvas must aspect-correct per family when a caller draws in "pixel" space.

### Bit math (reference, for the quantizer)

`half` — process pixel rows in pairs `(2y, 2y+1)`:
```
cell.ch = U+2580 '▀';  cell.fg = pixel(x, 2y);  cell.bg = pixel(x, 2y+1)
```
Degenerate: both equal → space (`' '`, bg) or full block (`█`, fg) to avoid
font seams.

`braille` — glyph = `U+2800 + mask`, dot→bit map is **not** raster order:
```
 (0,0)->0x01  (1,0)->0x08
 (0,1)->0x02  (1,1)->0x10
 (0,2)->0x04  (1,2)->0x20
 (0,3)->0x40  (1,3)->0x80
```
All set dots share the cell's single fg.

`quadrant`/`sextant` — lookup table from the on/off sub-grid bitmask to the
Unicode codepoint (U+2596… block for quadrants; U+1FB00 block for sextants),
fg = dot color, bg = background.

## Proposed shape in qorejs

A new widget `BlockCanvas`, sibling of the existing `Canvas`
(`src/tui/widgets/canvas.{h,cpp}`), reusing the same pattern:
- a private `tui::CellBuffer m_contentBuffer` for its own region,
- `clipsChildren() == true`, integrates with `paint()` + `blit` like `Canvas`,
- `QML_NAMED_ELEMENT(BlockCanvas)`, declarative + imperative.

It differs from `Canvas` in that callers draw in **pixel space**, and a
**quantizer** converts the pixel buffer → cells on paint. Internally it owns a
`width × height` 1-byte/pixel buffer (or 32-bit for `half` truecolor), sized
`cellCols * subX` by `cellRows * subY` where `(subX, subY)` come from the
family.

### API (sketch-level, not final)

```
BlockCanvas {
    family: BlockCanvas.Braille    // Half | Quadrant | Sextant | Braille
    fg: <color>                    // default dot/pixel color
    bg: <color>

    // pixel-space drawing (x,y in sub-cell pixels)
    setPixel(x, y, color = fg)     // half: truecolor; others: on + fg
    clearPixel(x, y)
    line(x0,y0,x1,y1, color)       // convenience (Bresenham)
    rect/fillRect(...)
    // image blit: caller hands a pixel array / ArrayBuffer
    drawImage(x, y, w, h, pixels)

    // introspection
    pixelWidth / pixelHeight       // = cellCols*subX, cellRows*subY (read-only)
}
```

- `family` is a `Q_ENUM` (mirror per V4 quirk #1 if inherited — here it's
  defined on the type so direct).
- For monochrome families a "color" arg beyond on/off only sets the cell fg
  for cells it touches (last-writer-wins per cell, document it).
- Pixel coords are auto-clipped to `pixelWidth/Height`; nothing throws on
  out-of-range (match `CellBuffer` silent-skip convention).

### Render path

`paint(CellBuffer& buf, ColorTier tier)`:
1. quantize `m_pixelBuffer` → `m_contentBuffer` cells per `family`,
2. `buf.blit(m_contentBuffer, 0,0, x(),y(), width(),height())` — same as
   `Canvas`. No new screen-buffer poking; diff/resize/scrollback untouched
   because the output is still ordinary cells.

`ColorTier` downgrade: on a low-color tier, `half`'s two truecolor pixels
collapse toward the nearest tier color (reuse whatever tier-mapping the
emitter already applies to `Cell.fg/bg` — confirm it happens at emit time so
the canvas needn't tier-map itself).

### Sizing / layout

- Self-measuring leaf: install a Yoga measure func returning the desired cell
  size, OR honor explicit width/height like `Canvas`. A `BlockCanvas` is a
  drawing region, so default to explicit/parent-driven sizing (like `Canvas`),
  with `pixelWidth/Height` derived from the resolved cell rect × `(subX,subY)`.
  Resolve `m_pixelBuffer` size in `applyLayoutResults()` (where `Canvas`
  already reacts to layout).

## Capability / portability caveats (must handle)

- **Glyph availability on the target font.** `half`/quadrant are near-
  universal; `sextant` (Unicode 13) and especially `braille` may be **missing
  on a bare Linux VT / serial console / minimal busybox getty** → tofu boxes.
  No reliable runtime probe exists for "is this glyph in the font," so:
  - default `family` to `half` (safest, also truecolor),
  - document that `braille`/`sextant` assume a modern emulator,
  - (later) allow a global override so an app on a known-good terminal opts up.
- **Aspect ratio.** Cells are ~1:2 (w:h). `half` pixels are ~square; `braille`
  2×4 pixels are tall-ish. Provide an `aspect`-aware coordinate so drawing a
  "circle" isn't an ellipse — or document pixel space as non-square and leave
  correction to the caller. Decide during prototyping.
- **`half` seam artifacts.** Some fonts render `▀`/`▄` with a hairline gap;
  the equal-pixels→space/full-block degenerate case mitigates the common
  solid-fill case.

## Build / scope guardrails

- **No QtGui, no new link deps.** This primitive is pure cell math + the
  existing `CellBuffer`. Verify `ldd` stays clean (CLAUDE.md "No QtQuick" /
  Core+Qml-only contract). A rasterizer would add a dep — that's the *next*
  plan, deliberately not here.
- Lives in the standalone `Tui` QML module (declarative `QML_NAMED_ELEMENT`),
  zero qorejs-core dependency — same as every other widget.

---

# Milestones

Two independent tracks; either can land first. `BigText` is the simpler, more
portable win; `BlockCanvas` is the richer primitive (and §3's substrate).

**Track A — `BigText` (FIGlet)**
1. **`FigFont` loader + smushing, headless tests.** Parse one bundled `.flf`,
   lay out a string to a char grid, unit-test known strings → expected grid
   (overlap/kerning) via the `Tui.Render`/inspect harness. De-risks the format.
2. **`BigText` widget** — measure-func self-sizing, `text`/`font`/`fg`/`bg`,
   blit via `beginPaint`. Ship a small curated font set as Qt resources.
   Example: a big clock / status banner.

**Track B — `BlockCanvas` (sub-cell)**
1. **Quantizers + tests (headless, no QML).** Implement `half` and `braille`
   pixel→cell quantizers as free functions over `CellBuffer`; unit-test the
   bit math (known pixel patterns → expected glyph + fg/bg) via the existing
   `Tui.Render`/inspect harness. Cheapest way to de-risk the core.
2. **`BlockCanvas` widget** wrapping a pixel buffer + quantizer, `half` +
   `braille` families, `setPixel`/`clearPixel`/`pixelWidth/Height`, paint via
   blit (mirror `Canvas`). Example: a sparkline / a braille sine wave.
3. **`quadrant` + `sextant` families**, `line`/`rect` conveniences,
   `drawImage(ArrayBuffer)`. Example: half-block image viewer (truecolor).
4. **Aspect handling + ColorTier downgrade verification**; capability docs +
   default-to-`half`. Tests under `tests/tui/`.

**Follow-up (separate plan): §3 font→braille raster.** Continuous-scale real
text: bundle stb_truetype, rasterize a glyph run to a coverage bitmap, down-map
onto `BlockCanvas` (braille for mono / half-blocks for 2-level AA). Consumes
Track B; gated on a braille-font capability assumption with `BigText` as the
graceful fallback.
