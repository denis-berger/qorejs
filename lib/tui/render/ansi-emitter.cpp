#include "ansi-emitter.h"

#include "ansi-palette.h"
#include "unicode-width.h"

#include <QByteArray>

#include <algorithm>
#include <cstdlib>

namespace tui {

namespace {

// -----------------------------------------------------------------------------

QByteArray envOr(const char* name, QByteArray fallback = {})
{
    const char* v = std::getenv(name);
    return v ? QByteArray(v) : fallback;
}

// -----------------------------------------------------------------------------

// xterm-style 6×6×6 cube + 24-step grayscale, total 240 of the 256-color
// palette (the first 16 are the regular ANSI colors and we don't touch
// them here). Matches the quantization xterm itself uses.
int quantize256(uint8_t r, uint8_t g, uint8_t b)
{
    if (r == g && g == b) {
        if (r < 8)
            return 16;
        if (r > 247)
            return 231;   // 232+(248-8)/10=256 is out-of-range; cap at 247
        return 232 + (r - 8) / 10;
    }
    auto step = [](uint8_t v) {
        if (v < 48)
            return 0;
        if (v < 115)
            return 1;
        return (v - 35) / 40;
    };
    return 16 + 36 * step(r) + 6 * step(g) + step(b);
}

// -----------------------------------------------------------------------------

// One of the 16 colors itself keeps its number. Any other: bit 0=R, 1=G, 2=B,
// 3=bright (any channel > 192). A dark color is not black yet: a text in it would be
// gone on a dark background, so a dark gray is number 8 and dark red number 1.
int quantize16(uint8_t r, uint8_t g, uint8_t b)
{
    const uint32_t rgb = (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
    for (int i = 0; i < 16; ++i)
        if (kAnsi16[i] == rgb)
            return i;

    const int high = std::max({r, g, b});
    if (high < 72)
        return 0;
    if (high < 128) {
        const int bits = (r > high / 2 ? 1 : 0) | (g > high / 2 ? 2 : 0) | (b > high / 2 ? 4 : 0);
        return bits == 7 ? 8 : bits;
    }

    int idx = 0;
    if (r > 127)
        idx |= 1;
    if (g > 127)
        idx |= 2;
    if (b > 127)
        idx |= 4;
    if (r > 192 || g > 192 || b > 192)
        idx |= 8;
    return idx;
}

// -----------------------------------------------------------------------------

void appendDecimal(QByteArray& out, int n)
{
    out += QByteArray::number(n);
}

// -----------------------------------------------------------------------------

void appendColorParams(QByteArray& out, uint32_t color, bool isBg, ColorTier tier)
{
    const uint8_t r = (color >> 16) & 0xFF;
    const uint8_t g = (color >>  8) & 0xFF;
    const uint8_t b =  color        & 0xFF;
    const int base = isBg ? 48 : 38;
    switch (tier) {
    case ColorTier::Truecolor:
        out += ';';
        appendDecimal(out, base);
        out += ";2;";
        appendDecimal(out, r); out += ';';
        appendDecimal(out, g); out += ';';
        appendDecimal(out, b);
        break;
    case ColorTier::Ansi256:
        out += ';';
        appendDecimal(out, base);
        out += ";5;";
        appendDecimal(out, quantize256(r, g, b));
        break;
    case ColorTier::Ansi16: {
        int idx = quantize16(r, g, b);
        int code = (idx < 8)
                   ? (isBg ? 40  : 30) + idx
                   : (isBg ? 100 : 90) + (idx - 8);
        out += ';';
        appendDecimal(out, code);
        break;
    }
    case ColorTier::Mono:
        break;
    }
}

// -----------------------------------------------------------------------------

QByteArray sgrFor(uint32_t fg, uint32_t bg, uint8_t attrs, ColorTier tier)
{
    QByteArray out = "\x1b[0";
    if (attrs & AttrBold)
        out += ";1";
    if (attrs & AttrDim)
        out += ";2";
    if (attrs & AttrItalic)
        out += ";3";
    if (attrs & AttrUnderline)
        out += ";4";
    if (attrs & AttrReverse)
        out += ";7";
    if (tier != ColorTier::Mono) {
        if (fg != ColorDefault)
            appendColorParams(out, fg, /*isBg*/false, tier);
        if (bg != ColorDefault)
            appendColorParams(out, bg, /*isBg*/true,  tier);
    }
    out += 'm';
    return out;
}

// -----------------------------------------------------------------------------

// Normalize style fields not relevant at the active tier so coalescing
// doesn't emit redundant SGRs.
struct Style {
    uint32_t fg;
    uint32_t bg;
    uint8_t  attrs;
    bool operator==(const Style&) const = default;
};

// -----------------------------------------------------------------------------

Style styleOf(const Cell& c, ColorTier tier)
{
    if (tier == ColorTier::Mono)
        return {ColorDefault, ColorDefault, c.attrs};
    return {c.fg, c.bg, c.attrs};
}

// -----------------------------------------------------------------------------

// What a cell holds is to be seen, never to be obeyed: a control character here
// (C0, DEL, C1) would start an escape sequence in the terminal of the user, made
// of the cells after it. Text of a device or a peer gets this far.
void appendGlyph(QByteArray& out, uint32_t ch)
{
    if (ch < 0x20 || (ch >= 0x7F && ch < 0xA0))
        ch = '?';
    else if (ch > 0x10FFFF || (ch >= 0xD800 && ch < 0xE000))
        ch = 0xFFFD;
    appendUtf8(out, ch);
}

} // namespace

// -----------------------------------------------------------------------------

ColorTier detectColorTier()
{
    if (!envOr("NO_COLOR").isEmpty())
        return ColorTier::Mono;
    const QByteArray ct = envOr("COLORTERM").toLower();
    if (ct == "truecolor" || ct == "24bit")
        return ColorTier::Truecolor;
    const QByteArray term = envOr("TERM");
    if (term.contains("256color"))
        return ColorTier::Ansi256;
    return ColorTier::Ansi16;
}

// -----------------------------------------------------------------------------

void emitFull(const CellBuffer& buf, ColorTier tier, QByteArray& out,
              int startRow)
{
    const int rows = buf.rows();
    const int cols = buf.cols();

    bool  havePrev = false;
    Style prev{};

    for (int r = 0; r < rows; ++r) {
        out += "\x1b[";
        appendDecimal(out, startRow + r);
        out += ";1H";
        for (int c = 0; c < cols; ++c) {
            const Cell& cell = buf.cellAt(c, r);
            if (cell.ch == kWideContinuation)
                continue;
            Style s = styleOf(cell, tier);
            if (!havePrev || !(s == prev)) {
                out += sgrFor(s.fg, s.bg, s.attrs, tier);
                prev     = s;
                havePrev = true;
            }
            appendGlyph(out, cell.ch);
        }
    }
    out += "\x1b[0m";
}

// -----------------------------------------------------------------------------

void emitDiff(const CellBuffer& oldBuf, const CellBuffer& newBuf,
              ColorTier tier, QByteArray& out, int startRow)
{
    const int rows = newBuf.rows();
    const int cols = newBuf.cols();

    // Dimension mismatch → full redraw.
    if (oldBuf.cols() != cols || oldBuf.rows() != rows) {
        emitFull(newBuf, tier, out, startRow);
        return;
    }

    bool  havePrev = false;
    Style prev{};
    const qsizetype before = out.size();

    for (int r = 0; r < rows; ++r) {
        int c = 0;
        while (c < cols) {
            // Skip identical cells.
            while (c < cols && oldBuf.cellAt(c, r) == newBuf.cellAt(c, r))
                ++c;
            if (c >= cols)
                break;

            // Found a dirty cell. Find the end of the dirty run.
            const int startCol = c;
            while (c < cols && !(oldBuf.cellAt(c, r) == newBuf.cellAt(c, r)))
                ++c;

            // Emit cursor move to the start of the dirty run.
            out += "\x1b[";
            appendDecimal(out, startRow + r);
            out += ';';
            appendDecimal(out, startCol + 1);
            out += 'H';

            // Emit styled chars for the dirty run.
            for (int dc = startCol; dc < c; ++dc) {
                const Cell& cell = newBuf.cellAt(dc, r);
                if (cell.ch == kWideContinuation)
                    continue;
                Style s = styleOf(cell, tier);
                if (!havePrev || !(s == prev)) {
                    out += sgrFor(s.fg, s.bg, s.attrs, tier);
                    prev     = s;
                    havePrev = true;
                }
                appendGlyph(out, cell.ch);
            }
        }
    }
    if (out.size() > before)        // no cell changed: nothing to reset
        out += "\x1b[0m";
}

} // namespace tui
