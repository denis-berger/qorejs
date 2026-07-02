# Scroll widgets sharing a bounded axis with siblings (header/body/footer)

> **RESOLVED (2026-06-30).** The "drop the measure func" direction below turned
> out to be the wrong shape: a measure-less filling leaf reintroduces the
> 0-size-first-frame trap (part 2) for no benefit. The fix that landed is
> **axis-aware measure** (`tui::scrollMeasureSize` in `tui-item.h`): a scroll
> widget's measure func reports **0 on the axis it flex-fills** (set from
> `Tui.fillWidth/Height` on the parent's main axis in `applyAttachedProps`) and
> the natural clamped size on the other axis. Reporting 0 (not the full offered
> height) makes the widget's flex basis 0, so `flexGrow` distributes the free
> space and the widget yields room to siblings — and because the measure func is
> *kept*, the node is never measure-less, so there is no 0-size first frame (the
> textedit synchronous-`inspect()` sentinel stays green). The make-or-break
> proof that `flexGrow` overrides a measured-0 basis in this Yoga build is
> `tests/tui/test-tui-fill-share.sh` (header + footer both visible, list still
> scrolls). `examples/tui/tui-fuzzy-finder.qml`'s help line now renders.
>
> The investigation notes below are retained for the record.

## The issue

A content-measuring scroll/clip widget (`List`, `SelectionList`, `Table`,
`Tree`, `TextEdit`) given `fillHeight` in a vertical stack **cannot shrink to
leave room for siblings below it** — a trailing element is pushed off-screen.
This is the ubiquitous **header + scrollable body + footer** (status bar)
layout. Example: `examples/tui/tui-fuzzy-finder.qml` — the body scrolls, but the
"↑/↓ select · Enter accept · Esc quit" help line beneath the `List` is clipped.

Status: **DONE (2026-06-30)** — see the RESOLVED note at the top. Scrolling was
already fixed (see below); the share-the-axis-with-a-sibling case is now fixed
via axis-aware measure (`scrollMeasureSize`).

## What is already done (commit context)

The measure funcs now clamp their reported size to the layout's offered extent
on both axes (`tui::clampMeasure` in `tui-item.h`, honoring Yoga's
`AtMost`/`Exactly` mode instead of returning full content size). This **bounds**
each scroll widget to its viewport so it scrolls/clips internally via its
`scrollOffset` rather than overflowing the screen — the original "list does not
scroll" bug. Covered by `tests/tui/test-tui-measure-clamp.sh`.

What clamp does NOT do: let the widget shrink *below* the available height to
make room for a sibling. It claims the whole offered height; the sibling
overflows off-screen.

## Why it's hard (the Yoga finding — don't re-derive)

A Yoga node **with a measure function will not shrink below its measured size on
a column's main axis** in this build. Verified exhaustively:

- `flexShrink: 1` on the widget — no effect on column height (does work on a
  **row's** width: a wide `List` beside a label DID shrink horizontally — the
  axis asymmetry is real and consistent).
- `min-height: 0` (the standard CSS "min-content floor" fix) — no effect.
- unclamped measure (large basis) + shrink — no effect.
- removing `flexGrow` — no effect (`Hgt=100` for a 100-row list in a 24-row
  screen, regardless).

The measured content size acts as an unshrinkable floor on the column main axis.
`ScrollView` avoids this entirely by carrying **no measure function** — it is
purely flex-driven (grow/shrink) and clips via `contentHeight`. That is the
model a `fillHeight` scroll widget needs to adopt to share the axis.

## Fix direction (and the trap)

Make a scroll widget that flex-fills its main axis behave like `ScrollView`:
drop the content measure on that axis so flex (grow + shrink) fully drives its
size and it yields space to siblings.

**The trap that failed once:** suppressing the measure func unconditionally
removed the *synchronous* size. A filling widget then reported size 0 until the
next deferred layout — a 0-size **first frame** (broke `tui-textedit.qml`'s
synchronous `inspect()` in `Component.onCompleted`; flicker risk in real apps).
The measure func is currently the only thing that sizes a filling widget during
the initial `componentComplete` → `doRender` pass.

So the real work is two-part:
1. Suppress the content measure on the fill axis (e.g. a `setScrollMeasure`-style
   registration the base toggles in `applyAttachedProps` when `fillWidth`/
   `fillHeight` flex-fills the main axis; keep it off-axis for natural sizing).
2. Ensure a flex-driven (measure-less) filling widget is **sized in the initial
   layout pass** so there is no 0-size first frame. Investigate the
   `componentComplete` → `applyAttachedPropsTree` → `YGNodeCalculateLayout`
   ordering in `tui-screen.cpp::doRender` and why grow doesn't resolve a
   filling, measure-less leaf synchronously there (a `ScrollView` as a direct
   child of `Screen` shows the same deferred-only sizing — `W=0` at sync
   `onCompleted`, correct at +50 ms). Likely the same root cause; fixing it
   benefits `ScrollView` too.

A scroll/clip widget should also default to `flexShrink: 1` (it does shrink on a
row's main axis, fixing horizontal sibling overflow) — harmless since shrink
only acts on overflow. Re-add this with the rest; it was reverted with the
abandoned spike to keep the landed change minimal.

## Workarounds available today

- Give the scroll widget an explicit/computed height (`Tui.preferredHeight` or
  bind to `Screen.rows` minus the header/footer rows).
- Wrap scrollable content in `ScrollView` (already flex-driven), which shares the
  bounded axis correctly.

## Verification (when implemented)

- `cmake --build build -j`; `ldd build/qml/Tui/*.so` shows no QtQuick/Gui.
- New fixture: a `Vbox { Label(header); List(fillHeight, 100 items); Label(footer) }`
  in an 80×24 `Screen` — assert BOTH header and footer are visible AND the list
  scrolls (jump `currentIndex` to the end, the window shifts).
- `tui-textedit.qml`'s synchronous `inspect()` still sees content (no 0-size
  first frame) — the regression that aborted the first attempt.
- `examples/tui/tui-fuzzy-finder.qml` shows its help line with the list filling.
- Full `tests/run-tests.sh` green.
