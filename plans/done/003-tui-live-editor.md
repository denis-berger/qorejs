# Live QML TUI Editor

A split-screen TUI application: edit QML source on the left, see the
rendered TUI preview on the right, updating as you type. Demonstrates
Canvas-based TUI-in-TUI embedding and exercises the full widget set.

This plan covers **framework changes first** (TextEdit widget,
acceptsTab property), then the **example application**.

---

## Part 1: Framework — `acceptsTab` property

Tab is currently intercepted unconditionally by
`TuiScreenBase::dispatchKeyEvent` (`tui_screen_base.cpp:204–211`) for
focus navigation. A code editor needs Tab delivered to the focused
widget for indentation.

### Files to modify

**`src/tui/tui_item.h`** — add near the other virtuals (after
`clipsChildren` at line 66):

```cpp
virtual bool acceptsTab() const;
```

**`src/tui/tui_item.cpp`** — add default implementation (after
`clipsChildren` impl):

```cpp
bool TuiItem::acceptsTab() const { return false; }
```

**`src/tui/tui_screen_base.cpp`** — replace the Tab block at lines
204–211:

```cpp
// BEFORE (current):
if (ev.key == tui::Tab && !(ev.modifiers & tui::Ctrl)) {
    if (ev.modifiers & tui::Shift)
        focusPrevious();
    else
        focusNext();
    m_dispatching = false;
    return;
}

// AFTER:
if (ev.key == tui::Tab && !(ev.modifiers & tui::Ctrl)) {
    bool itemAcceptsTab = m_focusedItem && m_focusedItem->acceptsTab();
    if (!itemAcceptsTab) {
        if (ev.modifiers & tui::Shift)
            focusPrevious();
        else
            focusNext();
        m_dispatching = false;
        return;
    }
}
```

When the focused item returns `acceptsTab() == true`, Tab falls
through to normal key dispatch and reaches the widget's `keyEvent`.

---

## Part 2: Framework — TextEdit widget

Multi-line text editor. Modeled on `Input` (single-line,
`src/tui/widgets/input.h/.cpp`) and `List` (scroll + measure,
`src/tui/widgets/list.cpp`).

### New files

- `src/tui/widgets/textedit.h`
- `src/tui/widgets/textedit.cpp`

### Registration

**`src/tui/register_tui.cpp`:**
- Add `#include "widgets/textedit.h"` after the `canvas.h` include
  (line 19)
- Add `qmlRegisterType<TuiTextEdit>("Tui", 1, 0, "TextEdit");` after
  the Canvas registration (after line 46)

**`CMakeLists.txt`:**
- Add `src/tui/widgets/textedit.cpp` after `canvas.cpp` (after
  line 82)

### Header: `textedit.h`

```cpp
#pragma once

#include "../tui_item.h"
#include <QStringList>

class TuiTextEdit : public TuiItem {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(int cursorRow READ cursorRow NOTIFY cursorRowChanged)
    Q_PROPERTY(int cursorCol READ cursorCol NOTIFY cursorColChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiTextEdit(QObject* parent = nullptr);

    QString text() const;              // m_lines.join('\n')
    void    setText(const QString& v); // v.split('\n') → m_lines

    int  lineCount() const;            // m_lines.size()
    int  cursorRow() const;
    int  cursorCol() const;

    bool readOnly() const;
    void setReadOnly(bool v);

    int  fg() const;
    void setFg(int v);
    int  bg() const;
    void setBg(int v);

    const QStringList& lines() const;  // needed by measure func

    bool acceptsTab() const override;  // returns true

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    void keyEvent(int key, const QString& text) override;

signals:
    void textChanged();
    void lineCountChanged();
    void cursorRowChanged();
    void cursorColChanged();
    void readOnlyChanged();
    void fgChanged();
    void bgChanged();

private:
    void ensureCursorVisible();
    void emitCursorChanged();

    QStringList m_lines{QString()};  // init: one empty line
    int  m_cursorRow = 0;
    int  m_cursorCol = 0;
    int  m_scrollOffset = 0;
    bool m_readOnly = false;
    int  m_fg = -1;
    int  m_bg = -1;
};
```

### Implementation: `textedit.cpp`

#### Measure function (anonymous namespace)

Same pattern as `list.cpp:18–30`. Computes `{maxLineWidth, lineCount}`
using `cellWidth()` helper (also from `list.cpp:9–16` — duplicate in
textedit.cpp's anonymous namespace, same as other widgets do).

```cpp
namespace {
int cellWidth(const QString& s) { /* same as list.cpp:9 */ }

YGSize textEditMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                           float, YGMeasureMode) {
    auto* te = static_cast<TuiTextEdit*>(YGNodeGetContext(node));
    if (!te) return {0, 0};
    float maxW = 0;
    for (const QString& line : te->lines()) {
        float w = cellWidth(line);
        if (w > maxW) maxW = w;
    }
    return {maxW, static_cast<float>(te->lineCount())};
}
} // namespace
```

#### Constructor

```cpp
TuiTextEdit::TuiTextEdit(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), textEditMeasureFunc);
}
```

No hardcoded height (unlike Input which does
`YGNodeStyleSetHeight(yogaNode(), 1.0f)`).

#### `text()` / `setText()`

```cpp
QString TuiTextEdit::text() const { return m_lines.join(QLatin1Char('\n')); }

void TuiTextEdit::setText(const QString& v) {
    QStringList newLines = v.split(QLatin1Char('\n'));
    if (newLines.isEmpty()) newLines.append(QString());
    if (m_lines == newLines) return;
    int oldCount = m_lines.size();
    m_lines = newLines;
    // Clamp cursor
    if (m_cursorRow >= m_lines.size())
        m_cursorRow = m_lines.size() - 1;
    if (m_cursorCol > m_lines[m_cursorRow].size())
        m_cursorCol = m_lines[m_cursorRow].size();
    ensureCursorVisible();
    emit textChanged();
    if (m_lines.size() != oldCount) emit lineCountChanged();
    emitCursorChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}
```

#### Property getters/setters

`fg`/`bg`/`readOnly` — identical pattern to Input (`input.cpp:31–52`).
Each setter: guard `== v`, set, emit, `scheduleRender()`.

`lineCount()` returns `m_lines.size()`.
`cursorRow()`/`cursorCol()` return the members.
`lines()` returns `const QStringList&`.

`acceptsTab()` returns `true`.

#### `ensureCursorVisible()`

Same logic as `List::ensureVisible` (`list.cpp:185–191`), vertical
only:

```cpp
void TuiTextEdit::ensureCursorVisible() {
    if (height() <= 0) return;
    if (m_cursorRow < m_scrollOffset)
        m_scrollOffset = m_cursorRow;
    else if (m_cursorRow >= m_scrollOffset + height())
        m_scrollOffset = m_cursorRow - height() + 1;
}
```

No horizontal scroll in v1. Lines longer than the widget clip at
`x() + width()` via `putString`'s `maxCol`.

#### `emitCursorChanged()`

```cpp
void TuiTextEdit::emitCursorChanged() {
    emit cursorRowChanged();
    emit cursorColChanged();
}
```

#### `keyEvent()`

Guard: `if (m_readOnly)` — only handle navigation keys (Up/Down/Left/
Right/Home/End/PageUp/PageDown), fall through for the rest.

**Printable input** (`key < tui::Escape && !text.isEmpty()`):
```cpp
m_lines[m_cursorRow].insert(m_cursorCol, text);
m_cursorCol += text.length();
emit textChanged();
ensureCursorVisible();
emitCursorChanged();
scheduleRender();
```

**Tab** (`tui::Tab`, key value `0x1001`):
Insert 4 spaces at cursor (same path as printable, with
`text = "    "`). acceptsTab ensures this key reaches us.

**Enter** (`tui::Enter`):
```cpp
QString tail = m_lines[m_cursorRow].mid(m_cursorCol);
m_lines[m_cursorRow].truncate(m_cursorCol);
m_lines.insert(m_cursorRow + 1, tail);
m_cursorRow++;
m_cursorCol = 0;
emit textChanged();
emit lineCountChanged();
ensureCursorVisible();
emitCursorChanged();
YGNodeMarkDirty(yogaNode());
scheduleLayout();
```

**Backspace** (`tui::Backspace`):
```cpp
if (m_cursorCol > 0) {
    m_lines[m_cursorRow].remove(m_cursorCol - 1, 1);
    m_cursorCol--;
    emit textChanged();
    ensureCursorVisible();
    emitCursorChanged();
    scheduleRender();
} else if (m_cursorRow > 0) {
    // Merge with previous line
    m_cursorCol = m_lines[m_cursorRow - 1].size();
    m_lines[m_cursorRow - 1] += m_lines[m_cursorRow];
    m_lines.removeAt(m_cursorRow);
    m_cursorRow--;
    emit textChanged();
    emit lineCountChanged();
    ensureCursorVisible();
    emitCursorChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}
```

**Delete** (`tui::Delete`):
```cpp
if (m_cursorCol < m_lines[m_cursorRow].size()) {
    m_lines[m_cursorRow].remove(m_cursorCol, 1);
    emit textChanged();
    scheduleRender();
} else if (m_cursorRow < m_lines.size() - 1) {
    m_lines[m_cursorRow] += m_lines[m_cursorRow + 1];
    m_lines.removeAt(m_cursorRow + 1);
    emit textChanged();
    emit lineCountChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}
```

**Navigation** (Left, Right, Up, Down, Home, End, PageUp, PageDown):

| Key | Logic |
|-----|-------|
| Left | col > 0 → col--; else if row > 0 → row--, col = line.size() |
| Right | col < line.size() → col++; else if row < lineCount-1 → row++, col = 0 |
| Up | row > 0 → row--, col = min(col, line.size()) |
| Down | row < lineCount-1 → row++, col = min(col, line.size()) |
| Home | col = 0 |
| End | col = m_lines[m_cursorRow].size() |
| PageUp | row = max(0, row - height()), col clamped |
| PageDown | row = min(lineCount-1, row + height()), col clamped |

After each: `ensureCursorVisible()`, `emitCursorChanged()`,
`scheduleRender()`.

Default: `TuiItem::keyEvent(key, text)` — pass unhandled keys up.

#### `paint()`

Follow `list.cpp:119–154` and `input.cpp:64–92` patterns:

```cpp
void TuiTextEdit::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || width() <= 0 || height() <= 0) return;

    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;
    int maxCol = x() + width();
    int h = height();

    for (int r = 0; r < h; ++r) {
        int lineIdx = m_scrollOffset + r;
        int row = y() + r;

        // Fill background for entire row
        for (int c = x(); c < maxCol; ++c)
            buf.setCell(c, row, {U' ', fg, bg, 0});

        if (lineIdx < m_lines.size())
            buf.putString(x(), row, m_lines[lineIdx], fg, bg, 0, maxCol);
    }

    // Cursor (same technique as input.cpp:84–91)
    if (hasActiveFocus()) {
        int visRow = m_cursorRow - m_scrollOffset;
        if (visRow >= 0 && visRow < h) {
            int cursorScreenCol = x() + m_cursorCol;
            if (cursorScreenCol >= x() && cursorScreenCol < maxCol) {
                int screenRow = y() + visRow;
                tui::Cell cursorCell = buf.cellAt(cursorScreenCol, screenRow);
                cursorCell.attrs = tui::AttrReverse;
                buf.setCell(cursorScreenCol, screenRow, cursorCell);
            }
        }
    }
}
```

### Required includes for `textedit.cpp`

```cpp
#include "textedit.h"
#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"
#include "tui/input/key.h"
```

Same set as `input.cpp` and `list.cpp`.

---

## Part 3: Testing the TextEdit widget

### `tests/fixtures/tui_textedit.qml`

```qml
import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    TextEdit {
        id: te
        Tui.fillWidth: true
        Tui.fillHeight: true
        text: "line one\nline two\nline three"
    }

    Component.onCompleted: {
        if (te.lineCount !== 3) {
            console.error("FAIL: lineCount=" + te.lineCount);
            exit(1);
        }
        if (te.cursorRow !== 0 || te.cursorCol !== 0) {
            console.error("FAIL: cursor not at origin");
            exit(1);
        }
        var snap = root.inspect();
        if (snap.indexOf("line one") < 0) {
            console.error("FAIL: line one missing: " + snap);
            exit(1);
        }
        if (snap.indexOf("line three") < 0) {
            console.error("FAIL: line three missing: " + snap);
            exit(1);
        }

        // Set text clears and resets
        te.text = "hello";
        if (te.lineCount !== 1) {
            console.error("FAIL: lineCount after set=" + te.lineCount);
            exit(1);
        }

        console.error("TUI_TEXTEDIT_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true;
            onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
```

### `tests/test_tui_textedit.sh`

PTY test (follow `test_tui_widgets.sh` pattern):

```bash
#!/usr/bin/env bash
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"; exit 0
fi

run_fixture() {
    local fixture="$1" marker="$2"
    local out clean
    out=$(script -qc "$BIN fixtures/$fixture" /dev/null 2>&1)
    clean=$(printf '%s' "$out" | tr -d '\r' | \
            sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
    if printf '%s' "$clean" | grep -q "$marker"; then
        return 0
    else
        echo "FAIL: $marker missing in $fixture"
        echo "--- output ---"
        echo "$clean"
        return 1
    fi
}

run_fixture tui_textedit.qml TUI_TEXTEDIT_OK || exit 1
echo "OK"
```

---

## Part 4: Example — `examples/tui/live-editor/`

First multi-file TUI example. Three QML files in a subdirectory.
QML component files must start with an uppercase letter
(`EditorPane.qml`, `PreviewPane.qml`) — the QML engine resolves them
by name relative to the importing file.

### Directory

```
examples/tui/live-editor/
    main.qml
    EditorPane.qml
    PreviewPane.qml
```

### Layout (main.qml)

```
Screen
├─ Vbox (fillWidth, fillHeight)
│  ├─ Hbox (fillWidth, flexGrow: 1)        ← main split
│  │  ├─ EditorPane (fillWidth, fillHeight, focus: true)
│  │  ├─ Label { text: "│"; Tui.fillHeight: true }
│  │  └─ PreviewPane (fillWidth, fillHeight)
│  └─ Label (status bar, fg: 0x000000, bg: 0x00CCCC)
└─ Timer { id: refreshTimer; interval: 400; repeat: false }
```

### main.qml — detailed

```qml
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property string filePath: argv.length > 1 ? argv[1] : ""

    property string defaultSource:
        'import QtQml 2.15\n' +
        'import Tui 1.0\n\n' +
        'Item {\n' +
        '    Vbox {\n' +
        '        Tui.fillWidth: true\n' +
        '        Label { text: "Hello from live editor!" }\n' +
        '        Progress { value: 0.6; Tui.fillWidth: true; showPercent: true }\n' +
        '        Hbox {\n' +
        '            Spinner {}\n' +
        '            Label { text: " Loading..." }\n' +
        '        }\n' +
        '    }\n' +
        '}'

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Hbox {
            Tui.fillWidth: true
            Tui.flexGrow: 1

            EditorPane {
                id: editor
                Tui.fillWidth: true
                Tui.fillHeight: true
                focus: true
                onSourceChanged: refreshTimer.restart()
            }

            Label {
                text: "│"
                Tui.fillHeight: true
                fg: 0x555555
            }

            PreviewPane {
                id: preview
                Tui.fillWidth: true
                Tui.fillHeight: true
            }
        }

        Label {
            Tui.fillWidth: true
            fg: 0x000000
            bg: 0x00CCCC
            text: {
                var s = " ";
                if (root.filePath) s += root.filePath + " | ";
                s += "Ln " + (editor.cursorRow + 1) +
                     ", Col " + (editor.cursorCol + 1);
                if (preview.lastError)
                    s += " | ERROR";
                return s;
            }
        }
    }

    Timer {
        id: refreshTimer
        interval: 400
        repeat: false
        onTriggered: preview.refresh(editor.source)
    }

    Component.onCompleted: {
        if (root.filePath) {
            var f = new QFile(root.filePath);
            if (f.open(QIODevice.ReadOnly)) {
                editor.source = f.readAll().toString();
                f.close();
            }
        }
        if (!editor.source)
            editor.source = root.defaultSource;

        refreshTimer.start();
    }

    // Ctrl+S = save (raw byte 0x13)
    onKeyPressed: function(key, text) {
        if (key === 0x13 && root.filePath) {
            var f = new QFile(root.filePath);
            if (f.open(QIODevice.WriteOnly)) {
                f.write(editor.source);
                f.close();
            }
        }
    }

    onInterrupted: exit(0)
}
```

**Key points:**
- `argv` is a global string array (`engine_setup.cpp`). `argv[0]` is
  the script path, `argv[1]` is the first user arg.
- `QFile` + `QIODevice.ReadOnly`/`WriteOnly` — same pattern as
  `examples/sysinfo.qml:14–17`.
- `refreshTimer.restart()` resets the 400ms debounce on every edit.
- Ctrl+S: in raw mode, Ctrl+S arrives as byte `0x13` (ASCII DC3).
  The key dispatch delivers it as `key=0x13` via `onKeyPressed`.
- No `async`/`await` (V4 quirk #2).

### EditorPane.qml

```qml
import QtQml 2.15
import Tui 1.0

Item {
    id: editorRoot

    property alias source: textEdit.text
    property alias cursorRow: textEdit.cursorRow
    property alias cursorCol: textEdit.cursorCol
    signal sourceChanged()

    TextEdit {
        id: textEdit
        Tui.fillWidth: true
        Tui.fillHeight: true
        focus: true
        fg: 0xDDDDDD
        bg: 0x1E1E1E
        onTextChanged: editorRoot.sourceChanged()
    }
}
```

### PreviewPane.qml

```qml
import QtQml 2.15
import Tui 1.0

Canvas {
    id: previewRoot
    bg: 0x222222

    property var previewObject: null
    property string lastError: ""

    function refresh(sourceQml) {
        // Tear down previous preview
        if (previewRoot.previewObject) {
            previewRoot.previewObject.destroy();
            previewRoot.previewObject = null;
        }
        previewRoot.clear();

        if (!sourceQml) return;

        // Try to instantiate the QML source inside this Canvas.
        // Canvas.clipsChildren() == true, so the preview is isolated.
        var obj = null;
        try {
            obj = Qt.createQmlObject(sourceQml, previewRoot);
        } catch (e) {
            // e.toString() gives "...:<line>: <message>" format.
            previewRoot.lastError = "" + e;
            var lines = previewRoot.lastError.split('\n');
            previewRoot.drawText(1, 1, "QML Error:", 0xFF4444);
            for (var i = 0; i < lines.length && i + 2 < previewRoot.height; i++)
                previewRoot.drawText(1, 2 + i, lines[i], 0xFF8888);
            return;
        }

        previewRoot.lastError = "";
        previewRoot.previewObject = obj;
    }
}
```

**Key points:**
- `Qt.createQmlObject(source, parent)` is confirmed working in qorejs
  — see `tests/fixtures/tui_inline_double.qml:12–14` for the
  try-catch error handling pattern.
- Canvas `clipsChildren()` returns `true` (`canvas.cpp:42`), so the
  dynamically created TUI tree renders only within the Canvas bounds.
- Canvas `clear()` (`canvas.cpp:27`) wipes the content buffer.
  Children are re-painted each frame by `paint()` → `paintSubTree()`.
- `drawText(col, row, text, fg, bg)` (`canvas.cpp:29–33`) writes
  directly into the content buffer for error display.
- `.destroy()` on the old object is standard QML — releases the
  component and its children.

### Preview content constraints

The QML source edited in TextEdit will be instantiated as a child of
the Canvas. This means:
- It should use `Item {}` as root (not `Screen` — only one Screen
  per process).
- TUI widgets inside it (`Label`, `Progress`, `Hbox`, etc.) render
  normally because Canvas paints them via `paintSubTree()`.
- The default source in `main.qml` demonstrates this pattern.

---

## Implementation order

1. `acceptsTab` on TuiItem (3 files: `tui_item.h`, `tui_item.cpp`,
   `tui_screen_base.cpp`)
2. TextEdit widget (`textedit.h`, `textedit.cpp`)
3. Register + CMake (`register_tui.cpp`, `CMakeLists.txt`)
4. Build and run existing tests — verify no regressions
5. TextEdit test fixture + shell script
6. Build and run new test
7. Create `examples/tui/live-editor/` directory
8. Write `main.qml`, `EditorPane.qml`, `PreviewPane.qml`
9. Run interactively — test editing, preview, errors, file load/save
10. Update `CLAUDE.md` roadmap, `plans/done/001-tui.md`, `examples/README.md`

---

## Testing

### TextEdit widget

**`tests/fixtures/tui_textedit.qml`** — set text with newlines,
verify `lineCount`, `cursorRow`/`cursorCol`, `inspect()` content.

**`tests/test_tui_textedit.sh`** — PTY test using `script` command,
marker-based (`TUI_TEXTEDIT_OK`). Same pattern as
`tests/test_tui_widgets.sh`.

### Live editor

**`tests/test_tui_live_editor.sh`** — PTY test: launch `main.qml`,
wait for initial render, verify Ctrl+C exits cleanly.

---

## Verification

1. `cmake --build build -j`
2. `tests/run_tests.sh` — all tests pass including new ones
3. `./build/qorejs examples/tui/live-editor/main.qml` — interactive
4. Type QML in the editor, verify preview updates after 400ms
5. Introduce a syntax error, verify error text appears in preview
6. Fix the error, verify preview recovers
7. `./build/qorejs examples/tui/live-editor/main.qml somefile.qml` —
   verify file loads into editor
