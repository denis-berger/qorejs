# TUI Repeater — keep the delegates when the model changes

Status: **decided** (2026-12-27), the recommendations of §5 were accepted. All three slices
done, see the status record at the end.
From the review (`plans/030-global-review.md`, slice 15 (f)). The Wui `Repeater` has done this from
the start (`plans/020-wui.md` §6.5); this is the backport named there.

## 1. Today

`model` of the TUI `Repeater` is a number. Every change of it destroys all delegates and makes new
ones. Measured with three rows of `Hbox { Label; Input; List; Label }`, "hello" typed into the
second, then `model` from 3 to 4:

- 4 delegates made, 3 destroyed; the typed text, the cursor in it and a property of the row are gone.
- The focus is put back by position (`focusPosition()`); nothing else is.

Two more things found on the way:

- `required property int index` in a delegate is 0 in every row, without a warning.
- `model: list.length` with `list[index]` in the delegate can run the binding of a row whose entry is
  gone: `TypeError: Value is undefined`. It depends on the order in which QML tells the bindings; seen
  with a list that was changed in place, then cut, then emptied. `lib/cli-view.qml` guards against it by hand.

`Repeater` of QtQuick destroys everything too when it gets another number or array (read in the
source of 6.12.1). It keeps items only for a `ListModel` or a C++ model.

## 2. Goal

A row keeps its delegate, and so its text, cursor, focus, scroll position and own properties, as long
as its entry is in the list, wherever it moves to.

```qml
Repeater {
    model: root.todos          // [{ id: 1, text: "..." }, ...]
    keyField: "id"
    delegate: Hbox {
        Label { text: index + 1 }
        Input { text: modelData.text }
    }
}
```

## 3. Design

The rules are those of Wui, so that a list is written the same way in both:

| | |
|-|-|
| `model` | a number, or an array (also a list from C++) |
| `keyField` | the field that tells which entry is which; without it by position |
| in the delegate | `modelData` and `index`, also as `required property` |
| same key | delegate stays, `modelData` and `index` change if they are others |
| other position | the item moves, focus included |
| key gone / new | only this delegate is destroyed / made |
| key twice | one warning, the last one wins |
| `delegate` or `keyField` changes | everything is made anew |

In the code:

- `wui-reconcile.h` is a function without Wui in it. It moves to a header both modules include, with
  the step before it (model to entries, keys, duplicates), which is in `wui-repeater.cpp` now.
- The object that gives a delegate its `index` gets `modelData` and change signals. No context
  properties (V4 quirk #42).
- `clearDelegates()` becomes "retire these": out of the tree at once, bindings off, deleted later, and
  the delegate whose handler runs keeps its context (R10-1). Rows that go are retired first, before a
  row that stays gets its new data.
- Items move with `insertChild()`, in one walk over the new order.
- A change during a change waits, as today.

Not planned: `ListModel` and other item models (as in Wui, until something needs one); making only
the rows that are in view (for long lists there are `List` and `Table`).

## 4. Measured with a prototype

About 100 lines in a copy of the source, not in the repository. Desktop, RelWithDebInfo, buffer
terminal, average of 20 changes (5 with 1000 rows), time until after the next frame. "Today" is
`model: list.length`. A form row is `Hbox { Label; Input; Checkbox; Button }`.

| Change | 20 form rows | 100 | 1000 | 1000 `Label` rows |
|--------|-------|-----|------|------|
| one more at the end | 2.3 → 1.4 ms | 4.3 → 1.9 ms | 50 → 7 ms | 16 → 2 ms |
| one more at the front | 2.8 → 1.5 ms | 4.6 → 1.9 ms | 47 → 10 ms | 19 → 3 ms |
| one less in the middle | 2.4 → 1.4 ms | 6.2 → 2.6 ms | 66 → 22 ms | 21 → 4 ms |
| the first to the end | 1.6 → 1.6 ms | 1.4 → 1.4 ms | 15 → 13 ms | 2.8 → 3.2 ms |
| one entry changed | 1.3 → 1.3 ms | 1.5 → 1.6 ms | 4.8 → 5.0 ms | 2.2 → 2.0 ms |

- Memory: 12.4 → 12.6 MiB for 1000 form rows, 5.7 → 6.0 MiB for 1000 labels, some 200 to 300 bytes
  a row.
- The gain for lists of usual size is what stays, not the time. **Not measured on a CM3+/CM4S.**
- Focus and text went along through "reverse", "to the end", another row going, and a row whose own
  button removes it. When the row with the focus goes, a neighbour gets it.
- 240 terminal, CLI and example tests with the prototype: 67 skipped (built without plugins), 2 failed,
  both because it also kept rows when the model is a number (§5, 1).

## 5. Decisions (all as recommended, 2026-12-27)

1. **What a number does.** Recommended: as today, everything is made anew. With a number nobody knows
   which row went: after `list.length` goes from 3 to 2 the first two rows would stay, and text typed
   into the second would stand beside the third entry. It also made the `TypeError` of §1 come in a
   case where it does not today. QtQuick does the same. The alternative, by position as in Wui, is
   better only where nothing but the length changes, such as rows for the height of a window.
2. **An array without `keyField`.** Recommended: by position, as in Wui and documented there: right for
   adding at the end, wrong for removing in the middle. The alternative, everything anew, loses the
   state for the most common change.
3. **Where the shared code goes.** Recommended: `lib/keyed-list/keyed-list.h`, only a header, included
   by `lib/tui` and `lib/wui`. The alternative is a copy in each.
4. **Which of our documents change.** Recommended: `tui-todo.qml`, `tui-menu.qml` and
   `tui-progress-3.qml` in `examples/tui/`, which have a list and use its length. Not the form of
   `lib/cli-view.qml`: it wants fresh fields for each command. Not `LogView`: its rows have no state.

## 6. What can break

- `model` is no `int` any more. A number, also one with a fraction (`root.height / 2`), stays a count, and
  the same count again changes nothing. `undefined` gives no rows; today it warns and keeps the old
  number. Text gives a warning, as in Wui.
- A delegate that declares a property `index` or `modelData` itself gets it set. Today `index` stays what
  the delegate says.
- With decision 1 as recommended, nothing changes for documents that have a number.

## 7. Slices

1. **Shared header**: Wui on it, no change in behaviour, its tests as they are.
2. **TUI `Repeater`**: arrays, `keyField`, `modelData`, `required property`. Tests in the buffer terminal:
   text, cursor, focus and own properties through every change of §4, a key twice, no key, a model that
   changes while a row is made, a row that removes itself, `Stack` and `RadioSet` with rows that move,
   a skin, memory over many changes; under AddressSanitizer too. `docs/tui/03-widgets.md`, release
   notes, `lib/tui/CLAUDE.md`.
3. **Examples** of decision 4, drawn before and after and compared.

## Status record

**Slice 1, shared header (2026-12-27).** `lib/keyed-list/keyed-list.h`, a header-only target for
`lib/tui` and `lib/wui`: entries, keys and warnings (`Reader`), and `reconcile()`. It is wired outside the
block for the desktop, because Wui is in the wasm build too; that module was built for wasm.

**Slice 2, TUI `Repeater` (2026-12-27).** As in §3, with the recommended decisions.

- When the row with the focus goes, the same item of the row that takes its place gets it: `Enter` on a
  "remove" button removes one row after the other.
- `required property string modelData` did not work in Wui either (since before 0.13.0): a property with
  a type takes no `QJSValue`. Both use `keyed::valueFor()` now.
- A row that changes the list to which `model` is bound, while it reads its data, is a binding loop for QML
  and refused, as it is for a number. It works from a handler of a key or a timer, or with a `model`
  that was assigned.
- Times as with the prototype, 1000 form rows, one more at the end: 44 → 6 ms; with a number as before.
- `tests/tui/test-tui-repeater-keyed.js` compares the warnings too. Full suite 403 tests, 0 failed, 3
  skipped; 223 terminal tests under AddressSanitizer and UBSAN without a report (59 skipped, built without
  plugins); 19 of the affected ones with Qt 6.12.1.

**Slice 3, examples (2026-12-27).** `tui-todo.qml`, `tui-menu.qml` and `tui-progress-3.qml` give their array
to the `Repeater`. Drawn in tmux with the old and the new file, keys included: the same, colors too.

By hand in tmux and in an xterm, with keys and mouse: a list with a note, "up" and "del" in each row. After
a click on "del" the focus stays where it was, in the note of another row for example: the handler of a
click runs before the button gets the focus, and then the button is gone. So it was before.
