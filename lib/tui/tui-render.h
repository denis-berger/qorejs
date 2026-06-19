#pragma once

#include <QJSValue>
#include <QObject>
#include <QtQmlIntegration>

// Singleton accessible as `Tui.Render` after `import Tui 1.0`. Thin script
// front-end onto CellBuffer + AnsiEmitter so tests (and curious users) can
// exercise the renderer in isolation, without a `Tui.Screen` or a PTY.
class TuiRender : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Render)
    QML_SINGLETON

public:
    explicit TuiRender(QObject* parent = nullptr) : QObject(parent) {}

    // Build a buffer from a JS spec and return its full-redraw ANSI bytes.
    // spec: {
    //   cols, rows : int
    //   tier? : "mono" | "16" | "256" | "truecolor" (default: detect)
    //   puts? : [ { col, row, text, fg?, bg?, attrs? }, ... ]
    // }
    // fg/bg are 0xRRGGBB ints (or null/undefined for terminal default).
    // attrs is a bitfield: 1=bold, 2=dim, 4=italic, 8=underline, 16=reverse.
    Q_INVOKABLE QString render(const QJSValue& spec);

    // Return a single cell's state as { ch, fg, bg, attrs }.
    // spec: same as render() + extra fields `col` and `row`.
    // fg/bg are null when unset (terminal default).
    Q_INVOKABLE QJSValue cellAt(const QJSValue& spec);

    // Build two buffers from JS specs and return the diff ANSI bytes.
    // spec: { old: { cols, rows, puts? }, new: { cols, rows, puts? }, tier? }
    Q_INVOKABLE QString renderDiff(const QJSValue& spec);

    // "mono" / "16" / "256" / "truecolor" based on $NO_COLOR / $COLORTERM /
    // $TERM. Re-reads env on each call so tests can vary it per-process.
    Q_INVOKABLE QString detectPalette() const;

    // Returns true once emitDiff() has a real diff algorithm (milestone 7).
    Q_INVOKABLE bool hasDiffSupport() const { return true; }

    // Display width of `s` in terminal cells (wcwidth-based; wide chars count
    // 2, combining/control 0). Lets a QML widget self-size to its text, the
    // same measurement the C++ Label uses internally.
    Q_INVOKABLE int textWidth(const QString& s) const;
};
