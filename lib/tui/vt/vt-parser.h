#pragma once

#include "tui/render/cell-buffer.h"
#include "tui/render/utf8-decoder.h"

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
// grid. Wide characters take two cells; a combining one is dropped, a cell holds
// one code point. LF performs a newline (CR+LF) — the cooked behaviour embedded log/shell
// streams expect, not the strict VT index; a bare "\n" therefore never
// staircases. This is deliberate for this widget's use case, not a general
// xterm.
//
// Deferred (one-liner-extensible later): DCS passthrough, application cursor
// keys (?1), charset designation, DA/DSR reports, REP.
namespace tui {

class VtParser {
public:
    VtParser();

    // Fits the live grid to cols x rows. With fewer rows it scrolls as far as the
    // line of the cursor needs, into the history; otherwise the content stays at
    // the top. Lines are cut, not wrapped anew. Scrollback rows keep their
    // (possibly wider) content; blitViewport() clips them to the current width.
    void resize(int cols, int rows);
    int  cols() const { return m_cols; }
    int  rows() const { return m_rows; }

    void feed(const QByteArray& bytes) { feed(bytes.constData(), bytes.size()); }
    void feed(const char* data, int len);

    // The live viewport the widget paints (and the cursor lives in).
    const CellBuffer& screen() const { return m_screen; }

    int  scrollbackSize() const { return m_scrollback.size(); }
    int  maxScrollback() const { return m_maxScrollback; }
    // How many rows have ever become history, also those that it has dropped since.
    quint64 pushedRows() const { return m_pushedRows; }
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

    // ESC c: as new, whatever a program left behind.
    void reset();

private:
    // --- byte state machine ---
    void handleByte(uint8_t b);
    void executeC0(uint8_t b);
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
    int  extendedColor(int i, uint32_t& color) const;

    void enterAltScreen(bool withCursor);
    void leaveAltScreen(bool withCursor);

    void saveCursor();
    void restoreCursor();
    // For resize(): the grid `buf` with its cursor row, one of the two there are.
    void fit(CellBuffer& buf, int cols, int rows, int& cursorRow, bool history);

    void copyRow(int dstRow, int srcRow);
    void blankRow(int row, int fromCol, int toCol);
    void pushScrollbackRow(const CellBuffer& buf, int row);

    // --- live grid + history ---
    int     m_cols = 0;
    int     m_rows = 0;
    CellBuffer m_screen;
    CellBuffer m_other;               // the one not shown: alt-screen, or the normal
                                      // one while m_altActive
    bool    m_altActive = false;
    // std::deque for O(1) pop_front: a QVector removeFirst memmoves the whole
    // tail on every scrolled line, O(n) per push over a large dump.
    std::deque<QVector<Cell>> m_scrollback;
    int     m_maxScrollback = 1000;
    quint64 m_pushedRows = 0;

    // --- cursor + pen ---
    int     m_curCol = 0;
    int     m_curRow = 0;
    bool    m_pendingWrap = false;    // ECMA-48 last-column deferred wrap
    uint32_t m_fg = ColorDefault;
    uint32_t m_bg = ColorDefault;
    uint8_t m_attrs = 0;
    bool    m_cursorVisible = true;
    bool    m_autowrap = true;

    // DECSC/DECRC, [0] of the normal screen and [1] of the alt-screen. ?1049 saves
    // in [0], so a full-screen program that uses DECSC itself does not lose the
    // place the shell was at.
    struct SavedCursor {
        int      col = 0;
        int      row = 0;
        uint32_t fg = ColorDefault;
        uint32_t bg = ColorDefault;
        uint8_t  attrs = 0;
    };
    SavedCursor m_saved[2];

    // DECSTBM scroll region, 0-based inclusive; defaults to the full screen.
    int     m_topMargin = 0;
    int     m_bottomMargin = 0;

    // --- parser state ---
    enum State { Ground, Esc, EscIntermed, Csi, CsiIntermed, StringSkip };
    State   m_state = Ground;
    static constexpr int kMaxParams = 32;
    QVector<int> m_params;            // parsed CSI params (empty param == 0)
    uint32_t m_subParams = 0;         // bit i: a ':' came before m_params[i], not a ';'
    uint8_t m_csiPrefix = 0;          // '?', '>', '=' or '<', a private sequence

    Utf8Decoder m_utf8;               // in the Ground state
};

} // namespace tui
