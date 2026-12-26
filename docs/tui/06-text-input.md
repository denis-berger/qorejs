# TUI Text Input

`Tui` has two text widgets — `Input` (single line) and `TextEdit` (multi-line)
— plus a real hardware terminal cursor that the focused text widget drives. This
page covers editing behavior and the cursor.

## Input — single line

```qml
Input {
    placeholderText: "username"
    focus: true
    onAccepted: login(text)
}
```

| Property | Type | |
|----------|------|---|
| `text` | string | content (read/write) |
| `placeholderText` | string | muted hint shown when empty |
| `maximumLength` | int | cap (0 = unlimited), as JS counts: an emoji is two |
| `cursorPosition` | int | caret index into `text`, never in the middle of an emoji |
| `overwriteMode` | bool | replace vs insert |
| `accepted()` | signal | `Enter` pressed |

Keys: text inserts at the caret; `←`/`→`/`Home`/`End` move it; `Backspace`/
`Delete` erase; `Insert` toggles `overwriteMode`; `Enter` emits `accepted()`.
`Input` consumes its arrows — leave it with `Tab` or a click elsewhere. A text wider than the
field scrolls with the caret.

## TextEdit — multi-line

```qml
TextEdit {
    Tui.fillWidth: true
    Tui.fillHeight: true
    text: "edit me\nacross lines"
}
```

| Property | Type | |
|----------|------|---|
| `text` | string | full multi-line content |
| `lineCount` | int | read-only |
| `cursorRow` / `cursorCol` | int | caret line/column in **characters** (read-only) |
| `readOnly` | bool | disable editing |
| `acceptsTab` | bool | `Tab` is for the text (default `true`, never with `readOnly`) |
| `overwriteMode` | bool | replace vs insert |

`TextEdit` scrolls in both directions to keep the caret visible (lines are not wrapped), is
wide-char aware, and claims `Tab` (inserts 4 spaces) via `acceptsTab`. The focus leaves it
with `Shift+Tab` or a click elsewhere, not with an arrow; with `readOnly` or
`acceptsTab: false`, `Tab` leaves it too. `↑` and `↓` keep their column over a shorter line.
Line ends of `text` become `\n`. `cursorRow`/`cursorCol` are the **text** caret
(line/column in characters), distinct from the on-screen cursor cell.

## Overwrite mode

Both widgets mirror Qt's `overwriteMode`: the `Insert` key toggles it; in
overwrite, a typed character replaces the one under the caret (up to the line
end) instead of shifting the rest right. The hardware cursor changes shape to
signal the mode (see below).

## The hardware cursor

The focused text widget drives the **real terminal cursor** — a genuine blinking
caret at the right cell, not a painted block — via `CUP` + `DECSCUSR`
(`ESC[ q`) appended to each frame:

- **insert mode** → blinking bar (`ESC[5 q`)
- **overwrite mode** → blinking block (`ESC[1 q`)

The blink is native (zero CPU). When no text widget is focused — or the focused
one is scrolled out of a clipping viewport — the cursor is hidden (`ESC[?25l`).
On exit the shape is reset so a crash never leaks a cursor style.

Disable it app-wide with `Screen.hardwareCursor: false` (default `true`); text
widgets then fall back to painting a synthetic cursor cell.

### Driving the cursor from QML

A custom/QML text widget reports its cursor through three base `Item`
properties:

| Property | Meaning |
|----------|---------|
| `cursorScreenCol` | 0-based buffer column of the caret |
| `cursorScreenRow` | 0-based buffer row |
| `cursorShape` | DECSCUSR code (e.g. 5 = blinking bar, 1 = blinking block) |

Set them and the `Screen` emits the cursor sequence for your widget when it's
focused — the same machinery the built-in widgets use. (Note these are *screen
cell* positions; `TextEdit`'s `cursorRow`/`cursorCol` are the *character* caret,
a different thing.)

```qml
Item {
    focus: true
    cursorScreenCol: x + caretColumn
    cursorScreenRow: y
    cursorShape: 5            // blinking bar
}
```

## Notes

- **Viewports.** A text widget inside a `clipsChildren` container
  ([ScrollView/Canvas](07-scrolling-and-clipping.md)) renders into a buffer-local
  space, so it shows the painted synthetic cursor, not the hardware one — the
  hardware cursor can't address a clipped sub-surface.
- See also: `examples/tui/tui-input-field.qml`, `tui-login.qml`,
  `tui-prompt.qml`, `tui-qml-text.qml`, and the `live-editor/` example.
