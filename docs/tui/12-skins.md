# TUI Skins

A **theme** ([theming.md](11-theming.md)) recolors widgets and swaps their chrome
characters. A **skin** goes further: it changes *how a widget draws and sizes
itself* — its whole appearance — while the widget keeps its state, behavior,
bindings, and signal handlers unchanged.

> Works in any QML host that `import Tui`.

## The model

A `Skin` is a **`widget-name → Component` map**. When a skin is in scope, the
widget you wrote (`Button { text: …; onClicked: … }`) stays the **one canonical
object** — `text`, `checked`, `clicked`, and every binding live on it. The skin
only supplies an internal **appearance child** that *reads the host widget* and
paints the chrome. The same `Button {}` therefore renders differently under
different skins, with identical behavior.

A skin swaps a widget's **appearance (paint + measure)**, not the widget
itself. It does **not** recompose a widget out of different sub-objects — that
would break the author's bindings and handlers (which target the original
object). If you need genuinely different structure, write a different widget.

Widgets with **no skin in scope** keep their built-in C++ look on a zero-overhead
fast path — output is byte-identical to a skin-less app.

## Writing a skin

A skin's appearance Component is an `Item` that reads its host through the
injected `host` context property and draws via `onPaintRequested`. Give it a
`contentWidth`/`contentHeight` so it self-measures.

```qml
import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    skin: Skin {
        name: "rounded"
        components: ({ "Button": buttonAppearance })

        property Component buttonAppearance: Component {
            Item {
                contentHeight: 1
                contentWidth: Render.textWidth(host.text) + 4    // "( " text " )"
                onPaintRequested: function(p) {
                    var fg = host.activeFocus ? 0       : 0x88ccff;
                    var bg = host.activeFocus ? 0x88ccff : -1;
                    p.text(0, 0, "( " + host.text + " )", fg, bg, 0);
                }
            }
        }
    }

    Vbox {
        Button { text: "Save";   focus: true; onClicked: console.log("saved") }
        Button { text: "Cancel"; onClicked: Qt.exit(0) }
    }
}
```

Both buttons now render as `( Save )` / `( Cancel )` but behave exactly as
before — `onClicked` still fires, focus/Tab/arrow navigation still work.

### The `host` and the painter

- **`host`** — the canonical widget. Read whatever state you need:
  `host.text`, `host.checked`, `host.value`, `host.activeFocus`, etc. Reading it
  in a binding (`contentWidth: …host.text…`) or in `onPaintRequested` makes the
  appearance track live changes.
- **`p`** (the `TuiPainter`) — item-local, auto-clipped:
  `p.text(col,row,s,fg,bg,attrs)`, `p.cell(...)`, `p.fill(...)`, `p.width()`,
  `p.height()`. `fg`/`bg` are `0xRRGGBB` or `-1` (unset); `attrs` are
  [`Tui.Attr`](11-theming.md#tuiattr) bits.
- **`Render.textWidth(s)`** — the column width of a string (wcwidth-aware), for
  self-measuring.

### Skinnable widgets

The map keys are widget names: `Label`, `Button`, `Checkbox`, `RadioButton`,
`Input`, `TextEdit`, `Progress`, `Spinner`, `List`, `SelectionList`, `Tree`,
`Table`. A skin need only map the widgets it restyles; everything else keeps its
default look.

## Scoping and inheritance

`skin:` resolves like `theme:` — it walks **up** the item tree, nearest wins, so
a panel can carry its own skin:

```qml
Screen {
    skin: appSkin                       // whole app

    Hbox {
        Vbox { Button { text: "main" } }     // appSkin
        Vbox {
            skin: minimalSkin                // this subtree only
            Button { text: "side" }
        }
    }
}
```

A `Skin` can also extend another via `base:` — `resolve()` walks the base chain,
so a skin overrides a few widgets and inherits the rest:

```qml
Skin {
    name: "myButtons"
    base: defaultSkin
    components: ({ "Button": myButton })   // Button restyled, all else from base
}
```

## Composition

Because the host is a real container (not just a paint surface), a skinned
widget can hold author children alongside its chrome:

```qml
Button {
    text: "Loading"
    Spinner { running: true }      // composed beside the button label
}
```

See `examples/tui/tui-compose.qml`.

## Default skin and the perf escape hatch

The `TuiQml` module ships `DefaultSkin` — a `Skin` mapping every widget name to
its pure-QML implementation. The plain C++ `Tui.*` types are the **perf skin**:
to opt one widget back to the fast C++ look inside an otherwise-skinned tree,
point its entry at a `Component { <Tui C++ widget> {} }`.

> **Maintenance note — host-reading default-skin twins.** The `TuiQml` twins are
> host-only skin appearances: pure paint/measure `Item`s that read the canonical
> C++ widget through the injected `host` context property and own no state or
> behavior of their own. Eight now do this correctly — `RadioButton`,
> `SelectionList`, `Tree` and the leaves `Label`, `Button`, `Checkbox`,
> `Progress`, `Spinner` — all covered by `tests/tui/test_tui_skin_hostread.sh`,
> with byte-for-byte skin≡fast-path parity for the leaves locked in
> `tests/tui/fixtures/tui_qml_widgets.qml`. **Still standalone (not yet
> host-only), so `DefaultSkin` paints empty chrome for them:** `Input`,
> `TextEdit`, `List`, `Table` — their C++ hosts must first expose
> cursor/scroll/selection/model state read-only for an appearance to read it.
> (The container twins `Hbox`/`Vbox`/`Stack` carry no host state and stay as
> they are.) Until then, use those four on the C++ fast path, not under a skin.

## Skins vs themes

| Want to… | Use |
|----------|-----|
| Recolor widgets, change attributes | [Theme](11-theming.md) color roles |
| Swap box-drawing / chrome characters (width-preserving) | [Theme](11-theming.md#glyphs) glyph roles |
| Change how a widget draws / sizes / arranges | **Skin** |

Themes and skins compose: a skinned appearance can still resolve theme roles
(via the same `host`) so one skin works across palettes.

## Notes

- **No-skin parity.** With no skin in scope, widgets use their built-in C++
  paint on the fast path — byte-identical to a pre-skin app, zero overhead.
- The internal appearance child is mouse-transparent (clicks fall through to the
  host) and hidden from the QML `children` list.
- See also: `examples/tui/tui-skin.qml` (app-wide + scoped skin),
  `examples/tui/tui-compose.qml` (composition), and the design record in
  `plans/tui-themes-styles.md`.
