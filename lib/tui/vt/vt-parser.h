#pragma once

#include "tui/render/cell-buffer.h"

#include <QByteArray>
#include <QVector>
#include <deque>

// VtParser — a small VT100/xterm-style terminal emulator core: a byte stream
// in, cell-grid mutations out (the inverse of ansi-emitter, which is
// cells->bytes). It owns a live CellBuffer viewport plus a capped scrollback
// ring; the Terminal widget (widgets/tui-terminal-view) paints the viewport and
// feeds the device stream in via feed().
//
// Scope is a device log + interactive shell over a byte channel (SEGGER RTT,
// a serial line, a socket): C0 controls, CSI cursor moves / erase / scroll /
// line-insert-delete, SGR colors (16/256/truecolor), DECSTBM scroll region,
// DECSC/DECRC save/restore, autowrap, and the DEC private modes a shell touches
// (DECTCEM ?25, autowrap ?7, alt-screen ?1049/?47/?1047). OSC/DCS titles and
// mouse/report sequences are parsed-and-discarded so they never corrupt the
// grid. LF performs a newline (CR+LF) — the cooked behaviour embedded log/shell
// streams expect, not the strict VT index; a bare "\n" therefore never
// staircases. This is deliberate for this widget's use case, not a general
// xterm.
//
// Deferred (one-liner-extensible later): DCS passthrough, application cursor
// keys (?1), charset designation, DA/DSR reports, REP, CJK double-width cursor
// advance (CellBuffer::putString's wide handling covers display only).
namespace tui {

class VtParser {
public:
    VtParser();

    // Reflow the live grid to cols x rows, preserving content top-aligned and
    // clamping the cursor. Scrollback rows keep their (possibly wider) content;
    // blitViewport() clips them to the current width when shown.
    void resize(int cols, int rows);
    int  cols() const { return m_cols; }
    int  rows() const { return m_rows; }

    void feed(const QByteArray& bytes) { feed(bytes.constData(), bytes.size()); }
    void feed(const char* data, int len);

    // The live viewport the widget paints (and the cursor lives in).
    const CellBuffer& screen() const { return m_screen; }

    int  scrollbackSize() const { return m_scrollback.size(); }
    int  maxScrollback() const { return m_maxScrollback; }
    void setMaxScrollback(int n);

    int  totalRows() const { return m_scrollback.size() + m_rows; }

    // Paint a `h`-row window of [scrollback ++ screen] into `out` (resized to
    // cols x h, pre-cleared). scrollOff=0 shows the live bottom; scrollOff>0
    // looks back into history (clamped). Used by the widget for paint() and for
    // Shift-PgUp/wheel scrollback navigation.
    void blitViewport(CellBuffer& out, int scrollOff, int h) const;

    struct Cursor { int col = 0; int row = 0; bool visible = true; };
    Cursor cursor() const { return { m_curCol, m_curRow, m_cursorVisible }; }

    // Test seam + debugger: the cell at (col,row) of the live viewport, or a
    // blank cell if out of bounds.
    Cell cellAt(int col, int row) const;

    // The cell at (col,row) of the DISPLAYED window — the same composition
    // blitViewport paints, so a scrolled-back row reads its history content.
    // Identical to cellAt() at scrollOff == 0.
    Cell cellAtViewport(int col, int row, int scrollOff, int h) const;

    // ED 2 equivalent: blank the live grid and drop the scrollback history.
    void clearAll();

private:
    // --- byte state machine ---
    void handleByte(uint8_t b);
    void executeC0(uint8_t b);
    void enterCsi(uint8_t b);        // first byte after ESC [ or ESC ? etc.
    void feedCsiByte(uint8_t b);
    void dispatchCsi(uint8_t finalByte);
    void dispatchEsc(uint8_t finalByte);  // two-char ESC X

    // --- CSI param accessors (empty/missing => default) ---
    int  param(int i, int def) const;   // 1-based; 0 treated as `def` (cursor moves)
    int  param0(int i, int def) const;  // 1-based; 0 is meaningful (SGR/erase)

    // --- grid mutation ---
    void putChar(uint32_t cp);
    void index();              // cursor down; scroll at bottom margin
    void nextLine();           // CR + index
    void scrollUp(int n);      // within scroll region; top rows -> scrollback (full region only)
    void scrollDown(int n);    // within scroll region
    void insertLines(int n);
    void deleteLines(int n);
    void insertChars(int n);
    void deleteChars(int n);
    void eraseChars(int n);
    void eraseDisplay(int mode);
    void eraseLine(int mode);
    void setMargins(int top, int bottom);
    void clampCursor();
    void clearPendingWrap();
    Cell currentCell(uint32_t cp) const;
    void applySgr();

    void enterAltScreen(bool saveCursor);
    void leaveAltScreen(bool restoreCursor);

    void copyRow(int dstRow, int srcRow);
    void blankRow(int row, int fromCol, int toCol);
    void pushScrollbackRow(int row);

    // --- live grid + history ---
    int     m_cols = 0;
    int     m_rows = 0;
    CellBuffer m_screen;
    CellBuffer m_alt;                 // alt-screen grid (swapped in on ?1049)
    bool    m_altActive = false;
    // std::deque for O(1) pop_front: a QVector removeFirst memmoves the whole
    // tail on every scrolled line, O(n) per push over a large dump.
    std::deque<QVector<Cell>> m_scrollback;
    int     m_maxScrollback = 1000;

    // --- cursor + pen ---
    int     m_curCol = 0;
    int     m_curRow = 0;
    bool    m_pendingWrap = false;    // ECMA-48 last-column deferred wrap
    uint32_t m_fg = ColorDefault;
    uint32_t m_bg = ColorDefault;
    uint8_t m_attrs = 0;
    bool    m_cursorVisible = true;
    bool    m_autowrap = true;

    // DECSC/DECRC + alt-screen save slots.
    int     m_saveCol = 0;
    int     m_saveRow = 0;
    uint32_t m_saveFg = ColorDefault;
    uint32_t m_saveBg = ColorDefault;
    uint8_t m_saveAttrs = 0;

    // DECSTBM scroll region, 0-based inclusive; defaults to the full screen.
    int     m_topMargin = 0;
    int     m_bottomMargin = 0;

    // --- parser state ---
    enum State { Ground, Esc, Csi, CsiIntermed, StringSkip };
    State   m_state = Ground;
    QVector<int> m_params;            // parsed CSI params (empty param == 0)
    bool    m_csiPrivate = false;     // '?' (or '>'/'=') prefix seen
    bool    m_csiHasSemicolon = false;

    // UTF-8 accumulator (Ground state).
    uint32_t m_utf8Accum = 0;
    int     m_utf8Remaining = 0;
};

} // namespace tui
