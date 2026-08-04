#include "vt-parser.h"

#include <algorithm>

namespace tui {

// Standard xterm 16-color palette (normal 0-7, bright 8-15). The output emitter
// downgrades per the host terminal's ColorTier, so the parser always stores RGB.
static const uint32_t kAnsi16[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
    0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
};

// ANSI 256 -> RGB. 0-15 = the 16 above; 16-231 = 6x6x6 cube (each channel
// 0/95/135/175/215/255); 232-255 = 24-step grayscale (8..238).
static uint32_t ansi256ToRgb(int n)
{
    if (n < 0)
        return ColorDefault;
    if (n < 16)
        return kAnsi16[n];
    if (n < 232) {
        n -= 16;
        const int levels[6] = {0, 95, 135, 175, 215, 255};
        int r = levels[(n / 36) % 6];
        int g = levels[(n / 6) % 6];
        int b = levels[n % 6];
        return (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
    }
    int v = 8 + (n - 232) * 10;
    return (uint32_t(v) << 16) | (uint32_t(v) << 8) | uint32_t(v);
}

// SGR truecolor (38;2;r;g;b / 48;2;r;g;b) channel clamp. xterm clamps each
// channel to [0,255]; without this an out-of-range channel (>=256) shifts into
// the high byte, and channel 65280 (0xFF00) << 16 == ColorDefault (0xFF000000),
// silently turning the colour into "terminal default".
static uint32_t clampChannel(int v)
{
    return uint32_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// -----------------------------------------------------------------------------

VtParser::VtParser() = default;

void VtParser::resize(int cols, int rows)
{
    if (cols < 1) cols = 1;
    if (rows < 1) rows = 1;
    if (cols == m_cols && rows == m_rows)
        return;

    CellBuffer next(cols, rows);
    next.clear();
    if (m_cols > 0 && m_rows > 0)
        next.blit(m_screen, 0, 0, 0, 0, std::min(cols, m_cols), std::min(rows, m_rows));
    m_screen = std::move(next);

    m_cols = cols;
    m_rows = rows;
    m_topMargin = 0;
    m_bottomMargin = rows - 1;
    if (m_altActive) {
        CellBuffer alt(cols, rows);
        alt.clear();
        m_alt = std::move(alt);
    }
    clampCursor();
    clearPendingWrap();
}

void VtParser::setMaxScrollback(int n)
{
    m_maxScrollback = std::max(0, n);
    while (m_scrollback.size() > size_t(m_maxScrollback))
        m_scrollback.pop_front();
}

// -----------------------------------------------------------------------------

void VtParser::feed(const char* data, int len)
{
    for (int i = 0; i < len; ++i)
        handleByte(static_cast<uint8_t>(data[i]));
}

void VtParser::handleByte(uint8_t b)
{
    // A multi-byte UTF-8 sequence runs even across state transitions only from
    // Ground; an ESC or C0 aborts an in-progress sequence.
    if (m_state == Ground && m_utf8Remaining > 0) {
        if ((b & 0xC0) == 0x80) {
            m_utf8Accum = (m_utf8Accum << 6) | (b & 0x3F);
            if (--m_utf8Remaining == 0) {
                putChar(m_utf8Accum);
                m_utf8Accum = 0;
            }
            return;
        }
        // Malformed continuation: fall through (drop the partial sequence).
        m_utf8Remaining = 0;
        m_utf8Accum = 0;
    }

    switch (m_state) {
    case Ground:
        if (b == 0x1B) {
            m_state = Esc;
        } else if (b < 0x20 || b == 0x7F) {
            executeC0(b);            // includes the 0x7F ignore
        } else if (b < 0x80) {
            putChar(b);
        } else {
            // Start a UTF-8 sequence.
            if ((b & 0xE0) == 0xC0) { m_utf8Accum = b & 0x1F; m_utf8Remaining = 1; }
            else if ((b & 0xF0) == 0xE0) { m_utf8Accum = b & 0x0F; m_utf8Remaining = 2; }
            else if ((b & 0xF8) == 0xF0) { m_utf8Accum = b & 0x07; m_utf8Remaining = 3; }
            // Invalid lead byte: drop.
        }
        break;

    case Esc:
        // Charset designation (ESC ( B etc.) and other 0x20-0x2F intermediates:
        // consume one intermediate then the final, ignoring the designation.
        if (b >= 0x20 && b <= 0x2F) {
            m_state = CsiIntermed;   // reuse as a one-shot skip
        } else if (b == '[') {
            m_params.clear();
            m_csiPrivate = false;
            m_csiHasSemicolon = false;
            m_state = Csi;
        } else if (b == ']' || b == 'P' || b == 'X' || b == '^' || b == '_') {
            m_state = StringSkip;   // OSC/DCS/SOS: body discarded below
        } else if (b >= 0x30 && b <= 0x7E) {
            dispatchEsc(b);
            m_state = Ground;
        } else if (b == 0x1B) {
            // ESC ESC: treat the second as a fresh escape start.
            m_state = Esc;
        } else {
            m_state = Ground;
        }
        break;

    case Csi:
        feedCsiByte(b);
        break;

    case CsiIntermed:
        // Swallow intermediates (charset multi-part, or the ESC ( B final).
        if (b >= 0x40 && b <= 0x7E)
            m_state = Ground;
        else if (b == 0x1B)
            m_state = Esc;
        // else keep skipping 0x20-0x2F
        break;

    case StringSkip:
        // OSC/DCS/SOS body: discard until BEL, or ST (ESC \). A bare ESC ends
        // the string and re-enters the escape parser so the next byte (often
        // '\' completing ST) is handled normally.
        if (b == 0x07)
            m_state = Ground;
        else if (b == 0x1B)
            m_state = Esc;
        break;
    }
}

// -----------------------------------------------------------------------------

void VtParser::executeC0(uint8_t b)
{
    switch (b) {
    case 0x07: // BEL
        break;
    case 0x08: // BS — cursor left, no wrap
        if (m_curCol > 0)
            m_curCol--;
        clearPendingWrap();
        break;
    case 0x09: // HT — next 8-col tab stop
        m_curCol = std::min(m_cols - 1, ((m_curCol / 8) + 1) * 8);
        clearPendingWrap();
        break;
    case 0x0A: // LF — newline (CR + index): cooked, the device-stream default
        nextLine();
        break;
    case 0x0B: // VT
    case 0x0C: // FF
        nextLine();
        break;
    case 0x0D: // CR
        m_curCol = 0;
        clearPendingWrap();
        break;
    default:
        break; // 0x00..0x06, 0x0E..0x1F, 0x7F: ignored
    }
}

// -----------------------------------------------------------------------------

void VtParser::feedCsiByte(uint8_t b)
{
    if (b == '?' || b == '>' || b == '=') {
        if (m_params.isEmpty() && !m_csiHasSemicolon)
            m_csiPrivate = true;
        return;
    }
    if (b >= 0x30 && b <= 0x39) {        // digit
        if (m_params.isEmpty())
            m_params.append(0);
        // Clamp: a CSI numeric param is at most a few digits in practice
        // (xterm caps near 16 bits). Unbounded accumulation overflows signed
        // int (UB) on a long digit run from a device stream, so stop growing
        // past a sane ceiling.
        int& v = m_params.last();
        if (v < 100000)
            v = v * 10 + (b - '0');
    } else if (b == ';') {
        m_csiHasSemicolon = true;
        // Cap the param count: a malformed stream of many ';' before a final
        // byte would grow m_params without bound. 32 is well over any real CSI
        // (xterm uses <= 16); once at the cap, further params are dropped.
        if (m_params.size() < 32)
            m_params.append(0);          // start a new (possibly empty) param
    } else if (b >= 0x20 && b <= 0x2F) { // intermediate
        m_state = CsiIntermed;
    } else if (b >= 0x40 && b <= 0x7E) { // final byte
        dispatchCsi(b);
        m_state = Ground;
    } else if (b == 0x1B) {
        m_state = Esc;
    } else {
        m_state = Ground;
    }
}

int VtParser::param(int i, int def) const
{
    // Cursor-move convention: missing OR zero => default (usually 1).
    if (i < 0 || i >= m_params.size())
        return def;
    return m_params[i] > 0 ? m_params[i] : def;
}

int VtParser::param0(int i, int def) const
{
    // SGR/erase convention: missing => default, zero is meaningful.
    if (i < 0 || i >= m_params.size())
        return def;
    return m_params[i];
}

// -----------------------------------------------------------------------------

void VtParser::dispatchCsi(uint8_t finalByte)
{
    if (m_csiPrivate) {
        if (finalByte == 'h' || finalByte == 'l') {
            const bool set = (finalByte == 'h');
            for (int i = 0; i < m_params.size(); ++i) {
                switch (m_params[i]) {
                case 7:   m_autowrap = set; break;
                case 12:  break;                    // cursor blink (cosmetic)
                case 25:  m_cursorVisible = set; break;
                case 47:                              // alt-screen (no save)
                case 1047:
                    if (set) enterAltScreen(false);
                    else leaveAltScreen(false);
                    break;
                case 1048:                            // save/restore cursor only
                    if (set) { m_saveCol = m_curCol; m_saveRow = m_curRow;
                               m_saveFg = m_fg; m_saveBg = m_bg; m_saveAttrs = m_attrs; }
                    else { m_curCol = m_saveCol; m_curRow = m_saveRow;
                           m_fg = m_saveFg; m_bg = m_saveBg; m_attrs = m_saveAttrs; clampCursor(); }
                    break;
                case 1049:                            // alt-screen (save cursor)
                    if (set) enterAltScreen(true);
                    else leaveAltScreen(true);
                    break;
                default: break;                      // mouse/report modes: ignored
                }
            }
        }
        return;
    }

    switch (finalByte) {
    case 'A': m_curRow -= param(0, 1); clampCursor(); clearPendingWrap(); return;
    case 'B': m_curRow += param(0, 1); clampCursor(); clearPendingWrap(); return;
    case 'C': m_curCol += param(0, 1); clampCursor(); clearPendingWrap(); return;
    case 'D': m_curCol -= param(0, 1); clampCursor(); clearPendingWrap(); return;
    case 'E': m_curRow += param(0, 1); m_curCol = 0; clampCursor(); clearPendingWrap(); return;
    case 'F': m_curRow -= param(0, 1); m_curCol = 0; clampCursor(); clearPendingWrap(); return;
    case 'G': m_curCol = param(0, 1) - 1; clampCursor(); clearPendingWrap(); return;
    case 'd': m_curRow = param(0, 1) - 1; clampCursor(); clearPendingWrap(); return;
    case 'H': case 'f':
        m_curRow = param(0, 1) - 1;
        m_curCol = param(1, 1) - 1;
        clampCursor();
        clearPendingWrap();
        return;
    case 'J': eraseDisplay(param0(0, 0)); return;
    case 'K': eraseLine(param0(0, 0)); return;
    case 'S': scrollUp(param(0, 1)); return;
    case 'T': scrollDown(param(0, 1)); return;
    case 'L': insertLines(param(0, 1)); return;
    case 'M': deleteLines(param(0, 1)); return;
    case '@': insertChars(param(0, 1)); return;
    case 'P': deleteChars(param(0, 1)); return;
    case 'X': eraseChars(param(0, 1)); return;
    case 'm': applySgr(); return;
    case 'r': { // DECSTBM
        int top = param(0, 1) - 1;
        int bottom = param0(1, m_rows) ;  // 0 or missing => last row
        if (bottom <= 0) bottom = m_rows;
        bottom -= 1;
        setMargins(top, bottom);
        m_curCol = 0; m_curRow = 0;       // cursor to origin
        clearPendingWrap();
        return;
    }
    case 's': // ANSI save cursor
        m_saveCol = m_curCol; m_saveRow = m_curRow;
        m_saveFg = m_fg; m_saveBg = m_bg; m_saveAttrs = m_attrs;
        return;
    case 'u': // ANSI restore cursor
        m_curCol = m_saveCol; m_curRow = m_saveRow;
        m_fg = m_saveFg; m_bg = m_saveBg; m_attrs = m_saveAttrs;
        clampCursor(); clearPendingWrap();
        return;
    default:
        return;  // 'g','c','n','t','q','`' and others: ignored
    }
}

void VtParser::dispatchEsc(uint8_t finalByte)
{
    switch (finalByte) {
    case '7': // DECSC
        m_saveCol = m_curCol; m_saveRow = m_curRow;
        m_saveFg = m_fg; m_saveBg = m_bg; m_saveAttrs = m_attrs;
        break;
    case '8': // DECRC
        m_curCol = m_saveCol; m_curRow = m_saveRow;
        m_fg = m_saveFg; m_bg = m_saveBg; m_attrs = m_saveAttrs;
        clampCursor(); clearPendingWrap();
        break;
    case 'D': index(); break;        // IND
    case 'E': nextLine(); break;     // NEL
    case 'M':                        // RI — reverse index
        if (m_curRow == m_topMargin)
            scrollDown(1);
        else if (m_curRow > 0)
            m_curRow--;
        clearPendingWrap();
        break;
    case 'c': // RIS — full reset
        clearAll();
        m_fg = m_bg = ColorDefault;
        m_attrs = 0;
        m_cursorVisible = true;
        m_autowrap = true;
        m_curCol = m_curRow = 0;
        clearPendingWrap();
        break;
    default:
        break; // '=', '>', '(', etc.: ignored (app-keypad/charset)
    }
}

// -----------------------------------------------------------------------------
// Grid mutation

Cell VtParser::currentCell(uint32_t cp) const
{
    Cell c;
    c.ch = cp;
    c.fg = m_fg;
    c.bg = m_bg;
    c.attrs = m_attrs;
    return c;
}

void VtParser::putChar(uint32_t cp)
{
    // Treat a NUL as a blank (some streams pad with 0x00).
    if (cp == 0)
        cp = ' ';

    if (m_pendingWrap && m_autowrap) {
        m_curCol = 0;
        index();
        m_pendingWrap = false;
    }
    if (m_curCol >= m_cols)
        m_curCol = m_cols - 1;
    if (m_curRow >= m_rows)
        m_curRow = m_rows - 1;

    m_screen.setCell(m_curCol, m_curRow, currentCell(cp));

    if (m_curCol == m_cols - 1) {
        m_pendingWrap = true;          // deferred wrap (LCF)
    } else {
        m_curCol++;
        m_pendingWrap = false;
    }
}

void VtParser::index()
{
    if (m_curRow == m_bottomMargin) {
        scrollUp(1);
    } else if (m_curRow < m_rows - 1) {
        m_curRow++;
    }
    clearPendingWrap();
}

void VtParser::nextLine()
{
    m_curCol = 0;
    index();
}

void VtParser::clampCursor()
{
    if (m_curCol < 0) m_curCol = 0;
    if (m_curRow < 0) m_curRow = 0;
    if (m_curCol >= m_cols) m_curCol = m_cols - 1;
    if (m_curRow >= m_rows) m_curRow = m_rows - 1;
}

void VtParser::clearPendingWrap()
{
    m_pendingWrap = false;
}

void VtParser::copyRow(int dstRow, int srcRow)
{
    for (int c = 0; c < m_cols; ++c)
        m_screen.setCell(c, dstRow, m_screen.cellAt(c, srcRow));
}

void VtParser::blankRow(int row, int fromCol, int toCol)
{
    Cell blank = currentCell(' ');
    blank.fg = ColorDefault;
    blank.bg = ColorDefault;
    blank.attrs = 0;
    int lo = std::max(0, fromCol);
    int hi = std::min(m_cols - 1, toCol);
    for (int c = lo; c <= hi; ++c)
        m_screen.setCell(c, row, blank);
}

void VtParser::pushScrollbackRow(int row)
{
    QVector<Cell> line;
    line.reserve(m_cols);
    for (int c = 0; c < m_cols; ++c)
        line.append(m_screen.cellAt(c, row));
    m_scrollback.push_back(std::move(line));
    while (m_scrollback.size() > size_t(m_maxScrollback))
        m_scrollback.pop_front();
}

void VtParser::scrollUp(int n)
{
    if (m_rows <= 0 || n <= 0)
        return;
    int region = m_bottomMargin - m_topMargin + 1;
    if (n > region) n = region;
    bool fullRegion = (m_topMargin == 0 && m_bottomMargin == m_rows - 1);

    // Rows leaving the top of a full-screen region become history (the alt
    // screen has none). Push them in order BEFORE the shift overwrites them.
    if (fullRegion && !m_altActive)
        for (int i = 0; i < n; ++i)
            pushScrollbackRow(m_topMargin + i);

    for (int r = m_topMargin; r <= m_bottomMargin - n; ++r)
        copyRow(r, r + n);
    for (int r = m_bottomMargin - n + 1; r <= m_bottomMargin; ++r)
        blankRow(r, 0, m_cols - 1);
}

void VtParser::scrollDown(int n)
{
    if (m_rows <= 0 || n <= 0)
        return;
    int region = m_bottomMargin - m_topMargin + 1;
    if (n > region) n = region;
    for (int r = m_bottomMargin; r >= m_topMargin + n; --r)
        copyRow(r, r - n);
    for (int r = m_topMargin; r < m_topMargin + n; ++r)
        blankRow(r, 0, m_cols - 1);
}

void VtParser::insertLines(int n)
{
    if (m_curRow < m_topMargin || m_curRow > m_bottomMargin)
        return;
    int region = m_bottomMargin - m_curRow + 1;
    if (n > region) n = region;
    for (int r = m_bottomMargin; r >= m_curRow + n; --r)
        copyRow(r, r - n);
    for (int r = m_curRow; r < m_curRow + n; ++r)
        blankRow(r, 0, m_cols - 1);
    clearPendingWrap();
}

void VtParser::deleteLines(int n)
{
    if (m_curRow < m_topMargin || m_curRow > m_bottomMargin)
        return;
    int region = m_bottomMargin - m_curRow + 1;
    if (n > region) n = region;
    for (int r = m_curRow; r <= m_bottomMargin - n; ++r)
        copyRow(r, r + n);
    for (int r = m_bottomMargin - n + 1; r <= m_bottomMargin; ++r)
        blankRow(r, 0, m_cols - 1);
    clearPendingWrap();
}

void VtParser::insertChars(int n)
{
    if (n > m_cols - m_curCol) n = m_cols - m_curCol;
    if (n <= 0) return;
    for (int c = m_cols - 1; c >= m_curCol + n; --c)
        m_screen.setCell(c, m_curRow, m_screen.cellAt(c - n, m_curRow));
    blankRow(m_curRow, m_curCol, m_curCol + n - 1);
    clearPendingWrap();
}

void VtParser::deleteChars(int n)
{
    if (n > m_cols - m_curCol) n = m_cols - m_curCol;
    if (n <= 0) return;
    for (int c = m_curCol; c < m_cols - n; ++c)
        m_screen.setCell(c, m_curRow, m_screen.cellAt(c + n, m_curRow));
    blankRow(m_curRow, m_cols - n, m_cols - 1);
    clearPendingWrap();
}

void VtParser::eraseChars(int n)
{
    if (n > m_cols - m_curCol) n = m_cols - m_curCol;
    if (n <= 0) return;
    blankRow(m_curRow, m_curCol, m_curCol + n - 1);
    // ECH does not move the cursor or reset pendingWrap.
}

void VtParser::eraseDisplay(int mode)
{
    switch (mode) {
    case 0: // cursor -> end
        blankRow(m_curRow, m_curCol, m_cols - 1);
        for (int r = m_curRow + 1; r < m_rows; ++r)
            blankRow(r, 0, m_cols - 1);
        break;
    case 1: // start -> cursor
        for (int r = 0; r < m_curRow; ++r)
            blankRow(r, 0, m_cols - 1);
        blankRow(m_curRow, 0, m_curCol);
        break;
    case 2: // whole screen
    case 3: // whole screen + scrollback (xterm)
        for (int r = 0; r < m_rows; ++r)
            blankRow(r, 0, m_cols - 1);
        if (mode == 3 && !m_altActive)
            m_scrollback.clear();
        break;
    default:
        break;
    }
    clearPendingWrap();
}

void VtParser::eraseLine(int mode)
{
    switch (mode) {
    case 0: blankRow(m_curRow, m_curCol, m_cols - 1); break;
    case 1: blankRow(m_curRow, 0, m_curCol); break;
    case 2: blankRow(m_curRow, 0, m_cols - 1); break;
    default: break;
    }
    clearPendingWrap();
}

void VtParser::setMargins(int top, int bottom)
{
    if (top < 0) top = 0;
    if (bottom >= m_rows) bottom = m_rows - 1;
    // Require at least a 2-row region; otherwise leave the margins untouched.
    if (top >= bottom)
        return;
    m_topMargin = top;
    m_bottomMargin = bottom;
}

// -----------------------------------------------------------------------------

void VtParser::applySgr()
{
    if (m_params.isEmpty()) {
        // Empty SGR ("ESC [ m") == reset.
        m_fg = m_bg = ColorDefault;
        m_attrs = 0;
        return;
    }

    for (int i = 0; i < m_params.size(); ++i) {
        int v = m_params[i];
        switch (v) {
        case 0: m_fg = m_bg = ColorDefault; m_attrs = 0; break;
        case 1: m_attrs |= AttrBold; break;
        case 2: m_attrs |= AttrDim; break;
        case 3: m_attrs |= AttrItalic; break;
        case 4: m_attrs |= AttrUnderline; break;
        case 5: break;                       // blink (ignored)
        case 7: m_attrs |= AttrReverse; break;
        case 8: break;                       // conceal (ignored)
        case 9: m_attrs |= AttrUnderline; break;  // strike -> treat as underline-ish
        case 22: m_attrs &= ~(AttrBold | AttrDim); break;
        case 23: m_attrs &= ~AttrItalic; break;
        case 24: m_attrs &= ~AttrUnderline; break;
        case 27: m_attrs &= ~AttrReverse; break;
        case 29: break;
        case 30: case 31: case 32: case 33:
        case 34: case 35: case 36: case 37:
            m_fg = kAnsi16[v - 30]; break;
        case 38: {
            // 38;5;N  or  38;2;r;g;b
            if (i + 1 < m_params.size() && m_params[i + 1] == 5) {
                if (i + 2 < m_params.size()) m_fg = ansi256ToRgb(m_params[i + 2]);
                i += 2;
            } else if (i + 1 < m_params.size() && m_params[i + 1] == 2) {
                if (i + 4 < m_params.size())
                    m_fg = (clampChannel(m_params[i + 2]) << 16)
                         | (clampChannel(m_params[i + 3]) << 8)
                         | clampChannel(m_params[i + 4]);
                i += 4;
            }
            break;
        }
        case 39: m_fg = ColorDefault; break;
        case 40: case 41: case 42: case 43:
        case 44: case 45: case 46: case 47:
            m_bg = kAnsi16[v - 40]; break;
        case 48: {
            if (i + 1 < m_params.size() && m_params[i + 1] == 5) {
                if (i + 2 < m_params.size()) m_bg = ansi256ToRgb(m_params[i + 2]);
                i += 2;
            } else if (i + 1 < m_params.size() && m_params[i + 1] == 2) {
                if (i + 4 < m_params.size())
                    m_bg = (clampChannel(m_params[i + 2]) << 16)
                         | (clampChannel(m_params[i + 3]) << 8)
                         | clampChannel(m_params[i + 4]);
                i += 4;
            }
            break;
        }
        case 49: m_bg = ColorDefault; break;
        case 90: case 91: case 92: case 93:
        case 94: case 95: case 96: case 97:
            m_fg = kAnsi16[v - 90 + 8]; break;
        case 100: case 101: case 102: case 103:
        case 104: case 105: case 106: case 107:
            m_bg = kAnsi16[v - 100 + 8]; break;
        default: break;
        }
    }
}

// -----------------------------------------------------------------------------

void VtParser::enterAltScreen(bool saveCursor)
{
    if (m_altActive)
        return;
    if (saveCursor) {
        m_saveCol = m_curCol; m_saveRow = m_curRow;
        m_saveFg = m_fg; m_saveBg = m_bg; m_saveAttrs = m_attrs;
    }
    if (m_alt.cols() != m_cols || m_alt.rows() != m_rows) {
        CellBuffer alt(m_cols, m_rows);
        m_alt = std::move(alt);
    }
    m_alt.clear();
    m_screen.swap(m_alt);
    m_altActive = true;
    m_curCol = 0; m_curRow = 0;
    clearPendingWrap();
}

void VtParser::leaveAltScreen(bool restoreCursor)
{
    if (!m_altActive)
        return;
    m_screen.swap(m_alt);   // back to the normal buffer
    m_altActive = false;
    if (restoreCursor) {
        m_curCol = m_saveCol; m_curRow = m_saveRow;
        m_fg = m_saveFg; m_bg = m_saveBg; m_attrs = m_saveAttrs;
    }
    clampCursor();
    clearPendingWrap();
}

// -----------------------------------------------------------------------------

void VtParser::clearAll()
{
    if (m_altActive)
        m_screen.clear();
    else {
        CellBuffer blank(m_cols, m_rows);
        m_screen = std::move(blank);
    }
    m_scrollback.clear();
    m_curCol = 0; m_curRow = 0;
    clearPendingWrap();
}

Cell VtParser::cellAt(int col, int row) const
{
    if (col < 0 || col >= m_cols || row < 0 || row >= m_rows)
        return Cell{};
    return m_screen.cellAt(col, row);
}

Cell VtParser::cellAtViewport(int col, int row, int scrollOff, int h) const
{
    if (h < 1) h = 1;
    if (col < 0 || col >= m_cols || row < 0 || row >= h)
        return Cell{};

    const int total = totalRows();
    if (scrollOff < 0) scrollOff = 0;
    if (scrollOff > total - h) scrollOff = std::max(0, total - h);

    const int src = (total - h - scrollOff) + row;   // combined-buffer index
    if (src < 0)
        return Cell{};
    if (src < int(m_scrollback.size())) {
        const QVector<Cell>& line = m_scrollback[src];
        return col < line.size() ? line[col] : Cell{};
    }
    const int screenRow = src - m_scrollback.size();
    if (screenRow < 0 || screenRow >= m_rows)
        return Cell{};
    return m_screen.cellAt(col, screenRow);
}

void VtParser::blitViewport(CellBuffer& out, int scrollOff, int h) const
{
    if (h < 1) h = 1;
    if (out.cols() != m_cols || out.rows() != h)
        out.resize(m_cols, h);
    out.clear();

    int total = totalRows();
    if (scrollOff < 0) scrollOff = 0;
    if (scrollOff > total - h) scrollOff = std::max(0, total - h);

    int topSrc = total - h - scrollOff;   // combined-buffer index of window top
    for (int r = 0; r < h; ++r) {
        int src = topSrc + r;
        if (src < 0)
            continue;                     // above history (blank)
        if (src < int(m_scrollback.size())) {
            const QVector<Cell>& line = m_scrollback[src];
            for (int c = 0; c < m_cols && c < line.size(); ++c)
                out.setCell(c, r, line[c]);
        } else {
            int screenRow = src - m_scrollback.size();
            if (screenRow >= 0 && screenRow < m_rows)
                for (int c = 0; c < m_cols; ++c)
                    out.setCell(c, r, m_screen.cellAt(c, screenRow));
        }
    }
}

} // namespace tui
