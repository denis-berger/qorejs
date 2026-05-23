#pragma once

#include <QJSValue>
#include <QObject>

// Singleton accessible as `Tui.Render` after `import Tui 1.0`. Thin script
// front-end onto CellBuffer + AnsiEmitter so tests (and curious users) can
// exercise the renderer in isolation, without a `Tui.Screen` or a PTY.
class TuiRender : public QObject {
    Q_OBJECT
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

    // "mono" / "16" / "256" / "truecolor" based on $NO_COLOR / $COLORTERM /
    // $TERM. Re-reads env on each call so tests can vary it per-process.
    Q_INVOKABLE QString detectPalette() const;
};
