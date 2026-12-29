#pragma once

#include "tui/render/cell-buffer.h"
#include "tui/render/utf8-decoder.h"

#include <QByteArray>
#include <QVector>
#include <deque>

// A small terminal emulator: bytes in, cells out, with a history. The other way round than
// ansi-emitter. For the Terminal widget (widgets/tui-terminal-view).
//
// Made for the log and the shell of a device over a byte channel (RTT, a serial line, a socket): C0
// controls, CSI moves, erase, scroll, insert and delete, SGR with all colors, the scroll region
// (DECSTBM), DECSC and DECRC, autowrap, and the private modes a shell uses (?25, ?7, ?1049, ?47,
// ?1047). Titles (OSC, DCS), mouse modes and reports are read and dropped. A wide character takes
// two cells, a combining one is dropped, since a cell holds one code point.
//
// LF also goes back to the first column, other than in a real VT: that is what such devices expect.
//
// Not there: DCS passthrough, application cursor keys (?1), charsets, DA/DSR reports, REP.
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

    // What a program sees, and where its cursor is.
    const CellBuffer& screen() const { return m_screen; }

    int  scrollbackSize() const { return m_scrollback.size(); }
    int  maxScrollback() const { return m_maxScrollback; }
    // How many rows have ever become history, also those that it has dropped since.
    quint64 pushedRows() const { return m_pushedRows; }
    void setMaxScrollback(int n);

    int  totalRows() const { return m_scrollback.size() + m_rows; }

    // The `h` rows that are shown, into `out`: 0 is the live end, scrollOff > 0 goes back into the
    // history, as far as there is one.
    void blitViewport(CellBuffer& out, int scrollOff, int h) const;

    struct Cursor { int col = 0; int row = 0; bool visible = true; };
    Cursor cursor() const { return { m_curCol, m_curRow, m_cursorVisible }; }

    // A cell of the live screen, blank outside.
    Cell cellAt(int col, int row) const;

    // A cell of what blitViewport() shows.
    Cell cellAtViewport(int col, int row, int scrollOff, int h) const;

    // Clears the screen and the history.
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
    // A deque: each line that scrolls takes one away at the front.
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
