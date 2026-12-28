# TUI Widgets

A reference for the visual widgets in the `Tui` module. Every widget is an
`Item`, so it also carries the base properties — `x`/`y`/`width`/`height`,
`visible`, `focus`/`activeFocus`, `border`/`borderTitle`/`borderFg`/`borderBg`,
the `Tui.*` [layout](02-layout.md) attached properties, and `theme`/`skin`.

> `fg`/`bg` are `0xRRGGBB` integers, or `-1`/unset to defer to the
> [theme](11-theming.md) / terminal default.

## Label

Static (or bound) text. Self-sizes to its content, with a row for each line of the
text. With `wrap`, it word-wraps to its laid-out width and grows vertically instead.

| Property | Type | |
|----------|------|---|
| `text` | string | the displayed text (honors embedded `\n`) |
| `fg` / `bg` | int | colors |
| `wrap` | bool | word-wrap to the laid-out width (default `false`) |
| `lineCount` | int | read-only; rows of the text, after wrapping. Up to date when the layout is done |
| `spans` | list | per-character style overrides — see [Styled text](#styled-text) |
| `markup` | string | BBCode that compiles to `text` + `spans` — see [Styled text](#styled-text) |

```qml
Label { text: "Ready"; fg: 0x00ff00 }

// Word-wrapped paragraph constrained to 32 cells:
Label { width: 32; wrap: true; text: longParagraph }
```

When `wrap` is `true`, give the label a bounded width (an explicit `width`, or a
`Tui.fillWidth: true` inside a sized container); an unbounded label has nothing
to wrap against and breaks only at a `\n`. A word longer than the width is
hard-broken across cells. The indentation of a line stays if its first word fits behind it.

### Styled text

Beyond a single `fg`/`bg`, a `Label` can style individual character ranges.
There are two ways in, both resolving to the same data — a list of
`{ start, length, fg?, bg?, attrs? }` spans in **UTF-16 index space** (which
matches JS string indexing).

**`markup`** — a BBCode string compiled once, on assignment, into `text` (tags
stripped) plus a matching `spans` list. Use it for authored text with a few
styled runs — a help line, a colored log token:

```qml
Label { markup: "[b]ERROR[/b]: [fg=#ff5555]disk full[/]  ([dim]retry?[/])" }
```

| Tag | |
|-----|---|
| `[b]` `[dim]` `[i]` `[u]` `[rev]` | attribute — bold / dim / italic / underline / reverse |
| `[fg=#RRGGBB]` `[bg=#RRGGBB]` | color override, also as `#RGB` |
| `[/x]` or `[/]` | close (lenient pop; restores the prior style) |

Tags nest onto the current style (`[b][fg=#FF0000]hi[/b][/fg]` → "hi" is red
**and** bold). `[[` is a literal `[`; an unknown tag or bad hex passes through
verbatim, so a stray `[/note]` in a log line won't silently vanish. Setting
`markup` writes through `text` and `spans`, so don't mix it with hand-set
`text`/`spans` on the same label — last write wins.

**`spans`** — the data form, for *computed* styling (a fuzzy match's hit
indices, syntax highlighting). Each span overrides `fg`/`bg` when `>= 0` and
OR-merges `attrs` onto the label's base style:

```qml
Label {
    text: "disk full"
    spans: [ { start: 5, length: 4, fg: 0xff5555, attrs: Attr.Bold } ]   // "full"
}
```

With `wrap: true`, span offsets still index the whole `text`: a span that
crosses a line break continues on the next line, and the break itself (the
`\n` or the space wrapped at) is never painted.
[`List.highlightRanges`](#highlighting-matched-characters) builds on the same
span model.

## Button

A focusable, clickable label.

| Member | Type | |
|--------|------|---|
| `text` | string | label |
| `fg` / `bg` | int | colors |
| `clicked()` | signal | fired on `Enter`/`Space` (when focused) or a press with the left mouse button |

```qml
Button { text: "Save"; focus: true; onClicked: save() }
```

## Checkbox

A toggle. Toggles on `Space`/`Enter` **and** mouse press, emitting `toggled`
either way.

| Member | Type | |
|--------|------|---|
| `text` | string | label beside the box |
| `checked` | bool | state |
| `fg` / `bg` | int | colors |
| `toggled()` | signal | state changed |

```qml
Checkbox { text: "Enable logging"; checked: true; onToggled: apply(checked) }
```

## RadioButton / RadioSet

A `RadioSet` groups mutually-exclusive `RadioButton` children: exactly one is
checked at a time. The **set** is the focusable control (like `SelectionList` —
set `focus: true` on the `RadioSet`, not on each button), so it is a single
`Tab` stop. `Up`/`Down` (and `Home`/`End`) move the selection between options —
a radio group selects on move — and `Space`/`Enter` or a mouse press selects a
button directly. Selecting is one-way: the set unchecks the previous choice but
a button is never deselected. The checked button shows the focus highlight while
the set holds focus.

`RadioButton`:

| Member | Type | |
|--------|------|---|
| `text` | string | label beside the `(•)` indicator |
| `checked` | bool | state (normally driven by the enclosing set) |
| `fg` / `bg` | int | colors |
| `selected()` | signal | user activated this button |

`RadioSet`:

| Member | Type | |
|--------|------|---|
| `currentIndex` | int | index of the selected radio (writable); `-1` without any |
| `currentValue` | string | read-only; `text` of the selected radio |
| `spacing` | float | rows between options |
| `changed()` | signal | selection changed by the user; `currentIndexChanged` comes for every change |

On startup the set selects the first pre-`checked` child, or the first child
otherwise. The buttons may come and go, as with a `Repeater`: the selected one stays
selected, and when it goes the first one is selected. The `(•)`/`( )` indicator falls back to
`(*)`/`( )` when unicode is off.

```qml
RadioSet {
    focus: true
    onChanged: console.log("picked " + currentValue)
    RadioButton { text: "Red" }
    RadioButton { text: "Green" }
    RadioButton { text: "Blue" }
}
```

## Input

A single-line text field. See [Text input](06-text-input.md) for cursor and
editing detail.

| Member | Type | |
|--------|------|---|
| `text` | string | content (read/write) |
| `placeholderText` | string | shown (muted) when empty |
| `maximumLength` | int | max length as JS counts it, so an emoji is two (0 = unlimited) |
| `cursorPosition` | int | caret index |
| `overwriteMode` | bool | replace instead of insert (toggled by `Insert`) |
| `fg` / `bg` | int | colors |
| `accepted()` | signal | `Enter` pressed |

```qml
Input { placeholderText: "search…"; focus: true; onAccepted: run(text) }
```

## TextEdit

Multi-line editor. `Tab` inserts 4 spaces, so the focus leaves with `Shift+Tab` or a click;
with `readOnly` or `acceptsTab: false`, `Tab` leaves it too. See
[Text input](06-text-input.md).

| Member | Type | |
|--------|------|---|
| `text` | string | full content |
| `lineCount` | int | read-only |
| `cursorRow` / `cursorCol` | int | caret position in **characters** (read-only) |
| `readOnly` | bool | disable editing |
| `overwriteMode` | bool | replace vs insert |
| `fg` / `bg` | int | colors |

```qml
TextEdit { Tui.fillWidth: true; Tui.fillHeight: true; text: fileContents }
```

## Terminal

A real terminal emulator: feed it a device's byte stream and it renders the ANSI
(colors, cursor moves, line redraw, scrollback) into cells; every keystroke it
receives is re-encoded to the bytes a terminal would send and emitted on
`inputReceived`. The remote end does the line editing and the echo — so do **not**
echo locally, or every command appears twice.

| Member | Type | |
|--------|------|---|
| `scrollback` | int | max history rows (default 1000) |
| `newline` | string | bytes sent for Enter (default `"\r"`) |
| `write(data)` | method | feed the device stream in — a string, an `ArrayBuffer` or a typed array |
| `inputReceived(bytes)` | signal | re-encoded keystrokes out |
| `cellAt(col, row)` | method | `{ch, fg, bg, attrs}` — test/debug seam |
| `rowText(row, scrollOff)` | method | one displayed row as text, without the spaces at its end |
| `scrollbackRows()` | method | rows currently in history |

Understood: C0 controls, CSI cursor/erase/scroll/insert-delete, SGR
(16/256/truecolor + bold/dim/italic/underline/reverse, with `;` or `:`), DECSTBM
scroll region, DECSC/DECRC, autowrap, and `?25`/`?7`/`?1049` (alt-screen). OSC/DCS
strings and charset designations are parsed and discarded. `LF` is cooked (CR+LF),
so a device's bare `\n` does not staircase.

- Erased cells take the current background color, as in xterm.
- A wide character (CJK, emoji) takes two cells; a combining mark is dropped.
- When the widget gets lower, the screen scrolls so that the line of the cursor
  stays, and what leaves it at the top goes into the history. Lines are not wrapped
  anew when it gets narrower.
- While you look at the history, new lines do not move it. A key that is sent goes back to
  the end.
- `Shift`, `Alt` and `Ctrl` go along with the arrows, `Home`, `End`, `Insert`, `Delete`, the
  page keys and `F1` to `F12`, as xterm sends them (`ESC [ 3 ; 5 ~`).
- The remote end must be told the new size itself: the widget sends nothing on a
  resize.

```qml
Terminal {
    id: term
    focus: true
    Tui.fillWidth: true
    Tui.flexGrow: 1
    Component.onCompleted: {
        channel.textReceived.connect(function (t) { term.write(t); });
        term.inputReceived.connect(function (b) { channel.write(b); });
    }
}
```

Ctrl-C is swallowed by the terminal layer by default (it emits `interrupted` and
the app quits). To forward it to the remote end instead, set
`interceptCtrlC: false` on the hosting `Screen`/`InlineRegion` and pick another
quit key.

**Two scrollbacks, not one.** The widget's `scrollback` is a capped in-memory
ring, paged with the mouse wheel, discarded when the process exits. An
`InlineRegion` host also has `log(text)`, which writes into the *real* terminal
scrollback above the region — unlimited, searchable, copy-pasteable, and still
there after you quit. A stream you want to keep belongs there; only a stream that
must stay interleaved with the live prompt has to go through the widget, since
anything sharing a surface with a redrawing prompt gets repainted with it.
(Shift-PgUp/PgDn usually never reach the widget — the host terminal keeps them
for its own scrollback, which is normally what you want.)
`examples/rtt-tui.qml` shows both, switchable per run.

## List

Single-select string list with keyboard navigation and scrolling. This holds for
`SelectionList`, `Tree` and `Table` as well: the current row stays in view when the size, the
model or `currentIndex` changes, and `currentIndex` may be set before the model is there.

| Member | Type | |
|--------|------|---|
| `model` | string[] | the rows |
| `currentIndex` | int | selected row |
| `currentItem` | string | selected text (read-only) |
| `count` | int | read-only |
| `prefix` | string | marker drawn before the current row (else the theme's marker glyph) |
| `fg` / `bg` / `selectedFg` / `selectedBg` | int | colors |
| `highlightRanges` | int[][] | per-row matched char positions, index-aligned to `model` (see [below](#highlighting-matched-characters)) |
| `highlightFg` / `highlightBg` | int | highlight color (`-1` = unset) |
| `highlightAttrs` | int | [`Attr`](11-theming.md#attr) bits applied to highlighted cells |
| `accepted()` | signal | `Enter` on the current row |

```qml
List {
    model: ["one", "two", "three"]
    focus: true
    onAccepted: console.log(currentItem)
}
```

### Highlighting matched characters

To highlight individual characters in each row — fuzzy-search hits, a filtered
token — set `highlightRanges` to one int-array per row (indexed to `model`),
listing the matched character positions. Those positions render with
`highlightFg`/`highlightBg`/`highlightAttrs` overlaid on the row's base style
(and on the selected row too). This is the same span model as
[`Label.spans`](#styled-text): each position becomes a length-1 span.

```qml
List {
    model: files
    highlightRanges: matched        // [[0,3], [1], [], …] — one int[] per row
    highlightFg: 0xffd75f
    highlightAttrs: Attr.Bold
    focus: true
}
```

See `examples/tui/tui-fuzzy-finder.qml` for a working fuzzy finder.

## SelectionList

Multi-select list. A **cursor** (`currentIndex`) moves with the arrows
independently of the selection; `Space` toggles the cursor row's checkbox
(`[✓]`/`[ ]`, see [Glyphs](11-theming.md#glyphs)), and a mouse press toggles the clicked row. `Enter` emits
`accepted`.

| Member | Type | |
|--------|------|---|
| `model` | string[] | the rows |
| `currentIndex` | int | the cursor row (not the selection) |
| `count` | int | read-only |
| `selectedIndexes` | int[] | read-only; checked rows, ascending |
| `selectedItems` | string[] | read-only; checked rows' text |
| `fg` / `bg` / `selectedFg` / `selectedBg` | int | colors (`selected*` = cursor row) |
| `toggle(i)` / `selectAll()` / `clearSelection()` | method | mutate the selection |
| `isSelected(i)` | method | bool |
| `selectionChanged()` | signal | the checked rows changed, also by a new `model` |
| `accepted()` | signal | `Enter` on the cursor row |

> `selectedIndexes` / `selectedItems` are `QList`/`QStringList` — not
> `Array.isArray`, but they carry the full `Array.prototype` API (`.length`,
> `.map`, `.filter`, `.join`, …), so iterate directly.

```qml
SelectionList {
    model: ["Cheese", "Mushroom", "Onion"]
    focus: true
    onSelectionChanged: console.log(selectedIndexes.length + " chosen")
}
```

## Tree

Hierarchical, collapsible list. A node is a plain map
`{ label, children?, expanded?, data? }`; `model` is the array of root nodes.
Expanded nodes are flattened into a visible list, so scrolling and cursor
movement work like `List`. `Up`/`Down` move the cursor; `Right` expands (or
descends into the first child); `Left` collapses (or ascends to the parent);
`Enter` activates a leaf. A mouse click selects a row; clicking the
expand/collapse glyph toggles it.

| Member | Type | |
|--------|------|---|
| `model` | object[] | root nodes (`{label, children?, expanded?, data?}`) |
| `currentIndex` | int | cursor into the visible (flattened) rows |
| `currentNode` | object | read-only; the map at the cursor (`currentNodeChanged`) |
| `count` | int | read-only; number of visible rows |
| `indent` | int | cells per depth level (default 2) |
| `fg` / `bg` / `selectedFg` / `selectedBg` | int | colors (`selected*` = cursor row) |
| `expand(i)` / `collapse(i)` / `toggle(i)` | method | by visible index |
| `expandAll()` / `collapseAll()` | method | |
| `activated()` | signal | `Enter` on a leaf |
| `expandedChanged()` | signal | a node expanded/collapsed |

Glyphs are `▾`/`▸` (expanded/collapsed), falling back to `-`/`+` when unicode is
off. Set `expanded: true` on a node to have it open on load.

The cursor stays on its node when a branch above it opens or closes, only `currentIndex` is
another one then. When the branch it is in closes, it goes to the node that is closed. An equal
`model` assigned again changes nothing.

```qml
Tree {
    focus: true
    model: [
        { label: "src", expanded: true, children: [ { label: "main.cpp" } ] },
        { label: "docs", children: [ { label: "README.md" } ] }
    ]
    onActivated: console.log("open " + currentNode.label)
}
```

## Table

Multi-column data display.

| Member | Type | |
|--------|------|---|
| `columns` | list of `{ header, width, key }` | column definitions |
| `model` | list of maps | one map per row, keyed by column `key` |
| `currentIndex` | int | selected row |
| `currentItem` | map | selected row (read-only) |
| `count` | int | read-only |
| `showHeader` | bool | draw the header row |
| `separator` | string | inter-column separator |
| `fg`/`bg`/`selectedFg`/`selectedBg`/`headerFg`/`headerBg` | int | colors |
| `accepted()` | signal | `Enter` on the current row |

```qml
Table {
    columns: [ { header: "Name", width: 12, key: "name" },
               { header: "Size", width: 8,  key: "size" } ]
    model: [ { name: "a.txt", size: "1k" }, { name: "b.txt", size: "4k" } ]
    focus: true
}
```

### Per-cell styling

A cell value is usually a plain string. It may instead be a map
`{ text, fg?, bg?, attrs? }` to color a single cell — e.g. a bool `true`→green /
`false`→red, an enum tint, or a status badge (the table analogue of the line
renderer's coloring). Per-cell `fg`/`bg` win over the base **and** selection row
colors; `attrs` compose on top (so a selected styled cell still shows the
selection underline/reverse). A plain-string cell behaves exactly as before.

```qml
model: [
    { name: "router1", state: { text: "UP",   fg: 0x00FF00 } },
    { name: "router2", state: { text: "DOWN", fg: 0xFF0000 } },
    { name: "router3", state: "UP" }          // plain string — no cell color
]
```

Styling is whole-cell only (no intra-cell spans) and there is no per-cell
callback — encode richer presentation as separate columns or a custom widget.

## Progress

A horizontal bar, `value` in `0..1`.

| Member | Type | |
|--------|------|---|
| `value` | real | 0.0–1.0 |
| `filledChar` / `emptyChar` | string | track glyphs (per-instance, not theme) |
| `showPercent` | bool | append `NN%` |
| `fg` / `bg` | int | colors (fill = `accent` role, track = `muted`) |

```qml
Progress { value: 0.42; showPercent: true; Tui.fillWidth: true }
```

**Sub-cell precision.** With the default block fill (`█`) on a unicode terminal,
the bar advances at **eighth-of-a-cell** granularity: the boundary cell renders a
partial left block (`▏▎▍▌▋▊▉`), so a 10-cell bar shows 80 distinct steps instead
of 10. This is automatic — it needs no property. It falls back to whole-cell
rendering when the terminal is non-unicode (`Theme { unicode: false }`, or a
non-UTF-8 locale) or when `filledChar` is set to a custom glyph.

## Spinner

An animated activity indicator.

| Member | Type | |
|--------|------|---|
| `running` | bool | animate |
| `style` | enum | `Spinner.Dots` (default), `Spinner.Line`, `Spinner.Box`, `Spinner.Star` |
| `interval` | int | ms per frame |
| `fg` / `bg` | int | colors |

```qml
Spinner { running: true; style: Spinner.Dots }
```

## Repeater

Makes a `delegate` for each entry of `model` and puts them after itself into the
surrounding container.

```qml
property var todos: []                 // [{ id, title }]

Vbox {
    Repeater {
        model: root.todos
        keyField: "id"
        delegate: Hbox {
            Label { text: (index + 1) + ". " }
            Input { text: modelData.title }
        }
    }
}
```

| Member | Type | |
|--------|------|---|
| `model` | array or number | the entries, or how many |
| `keyField` | string | the field that tells which entry is which |
| `delegate` | Component | the default property |
| `count` | int | read-only |

A delegate reads `modelData` (its entry, with a number the same as `index`) and `index`, or
declares them: `required property var modelData`, `required property int index`. `model` is no
`ListModel`.

**With an array a row keeps its delegate** as long as its entry is there: the text typed into it,
the cursor, the focus and its own properties stay, also when the entry moves. Rows are made and
destroyed only for entries that come and go. When the row with the focus goes, the row that takes
its place gets it. This needs a `keyField`, because a script gives a new array for each change
(`todos = todos.concat(x)`; `todos.push(x)` notifies nothing). Without one the position tells the
rows apart: right for a list that changes at its end only, otherwise what was typed stands beside
the wrong entry. Of two entries with the same key the last one is shown, with a warning.

**With a number every change makes all delegates anew**, as in QtQuick. Use it for rows without a
state of their own (`model: 5`), and not as `model: todos.length`.

For a list with selection and scrolling take `List` or `Table`.

## Containers and overlays

`ScrollView`, `Canvas`, and `Viewport` are covered in
[Scrolling & clipping](07-scrolling-and-clipping.md); `Popup` in
[Overlays](08-overlays.md).

## Notes

- **Theming.** Each widget resolves [theme roles](11-theming.md) when `fg`/`bg`
  are left unset, so one palette restyles them all. Explicit `fg`/`bg` always
  win.
- **Both skins.** Every visual widget exists as a fast C++ type *and* a pure-QML
  twin (the default [skin](12-skins.md)); they render identically.
- See also: `examples/tui/tui-gallery.qml` exercises the full set on one screen.
