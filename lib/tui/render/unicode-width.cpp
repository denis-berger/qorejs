#include "unicode-width.h"

#include <QByteArray>

#include <algorithm>
#include <iterator>

namespace tui {

namespace {

struct Range {
    uint32_t first;
    uint32_t last;
};

// East Asian Wide and Fullwidth characters, and emoji, of Unicode 16. A table of our
// own: wcwidth() knows them only with a UTF-8 locale, and an embedded system often has
// no locale files at all. lib/wui/web/terminal.js has a copy (tests/test-wui-terminal.js
// compares them).
constexpr Range kWide[] = {
    {0x1100, 0x115F}, {0x231A, 0x231B}, {0x2329, 0x232A}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0},
    {0x23F3, 0x23F3}, {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2630, 0x2637}, {0x2648, 0x2653},
    {0x267F, 0x267F}, {0x268A, 0x268F}, {0x2693, 0x2693}, {0x26A1, 0x26A1}, {0x26AA, 0x26AB},
    {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA},
    {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705},
    {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755},
    {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C},
    {0x2B50, 0x2B50}, {0x2B55, 0x2B55}, {0x2E80, 0x3029}, {0x302E, 0x303E}, {0x3041, 0x3096},
    {0x309B, 0x3163}, {0x3165, 0xA4C6}, {0xA960, 0xA97C}, {0xAC00, 0xD7A3}, {0xF900, 0xFAD9},
    {0xFE10, 0xFE19}, {0xFE30, 0xFE6B}, {0xFF01, 0xFF60}, {0xFFE0, 0xFFE6}, {0x16FE0, 0x16FE3},
    {0x16FF0, 0x1B2FB}, {0x1D300, 0x1D376}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
    {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F200, 0x1F320}, {0x1F32D, 0x1F335},
    {0x1F337, 0x1F37C}, {0x1F37E, 0x1F393}, {0x1F3A0, 0x1F3CA}, {0x1F3CF, 0x1F3D3},
    {0x1F3E0, 0x1F3F0}, {0x1F3F4, 0x1F3F4}, {0x1F3F8, 0x1F43E}, {0x1F440, 0x1F440},
    {0x1F442, 0x1F4FC}, {0x1F4FF, 0x1F53D}, {0x1F54B, 0x1F54E}, {0x1F550, 0x1F567},
    {0x1F57A, 0x1F57A}, {0x1F595, 0x1F596}, {0x1F5A4, 0x1F5A4}, {0x1F5FB, 0x1F64F},
    {0x1F680, 0x1F6C5}, {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2}, {0x1F6D5, 0x1F6DF},
    {0x1F6EB, 0x1F6EC}, {0x1F6F4, 0x1F6FC}, {0x1F7E0, 0x1F7F0}, {0x1F90C, 0x1F93A},
    {0x1F93C, 0x1F945}, {0x1F947, 0x1F9FF}, {0x1FA70, 0x1FAF8}, {0x20000, 0x323AF},
};

// Formatting characters that take a cell all the same (the soft hyphen, signs that go
// around a number, format controls of the hieroglyphs).
constexpr Range kVisibleFormat[] = {
    {0x00AD, 0x00AD}, {0x0600, 0x0605}, {0x06DD, 0x06DD}, {0x070F, 0x070F}, {0x0890, 0x0891},
    {0x08E2, 0x08E2}, {0xFFF9, 0xFFFB}, {0x110BD, 0x110BD}, {0x110CD, 0x110CD},
    {0x13430, 0x1343F},
};

// Letters without a width of their own: the vowels and finals of a Hangul syllable
// that is written in parts, and two fillers.
constexpr Range kZeroLetters[] = {
    {0x1160, 0x11FF}, {0x3164, 0x3164}, {0xD7B0, 0xD7FF}, {0xFFA0, 0xFFA0},
};

template <size_t N>
bool isIn(const Range (&ranges)[N], uint32_t cp)
{
    const Range* r = std::lower_bound(std::begin(ranges), std::end(ranges), cp,
                                      [](const Range& a, uint32_t v) { return a.last < v; });
    return r != std::end(ranges) && r->first <= cp;
}

} // namespace

// -----------------------------------------------------------------------------

int charWidth(uint32_t cp)
{
    if (cp >= 0x20 && cp < 0x7F)
        return 1;
    if (cp == 0)
        return 0;
    if (cp < 0xA0 || (cp >= 0xD800 && cp < 0xE000) || cp > 0x10FFFF)
        return -1;
    if (cp < 0x300)
        return 1;
    switch (QChar::category(cp)) {
    case QChar::Mark_NonSpacing:
    case QChar::Mark_Enclosing:
        return 0;
    case QChar::Other_Format:
        return isIn(kVisibleFormat, cp) ? 1 : 0;
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return -1;
    default:
        break;
    }
    if (isIn(kZeroLetters, cp))
        return 0;
    return isIn(kWide, cp) ? 2 : 1;
}

// -----------------------------------------------------------------------------

int textWidth(const QString& s)
{
    int w = 0;
    for (uint32_t cp : ucs4FromQString(s))
        w += drawnWidth(cp);
    return w;
}

// -----------------------------------------------------------------------------

QVector<uint32_t> ucs4FromQString(const QString& s)
{
    QVector<uint32_t> out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ) {
        QChar c = s.at(i);
        if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) {
            out.append(QChar::surrogateToUcs4(c, s.at(i + 1)));
            i += 2;
        } else {
            out.append(c.unicode());
            i += 1;
        }
    }
    return out;
}

// -----------------------------------------------------------------------------

void appendUtf8(QByteArray& out, uint32_t cp)
{
    if (cp < 0x80) {
        out.append(char(cp));
    } else if (cp < 0x800) {
        out.append(char(0xC0 | (cp >> 6)));
        out.append(char(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.append(char(0xE0 | (cp >> 12)));
        out.append(char(0x80 | ((cp >> 6) & 0x3F)));
        out.append(char(0x80 | (cp & 0x3F)));
    } else {
        out.append(char(0xF0 | (cp >> 18)));
        out.append(char(0x80 | ((cp >> 12) & 0x3F)));
        out.append(char(0x80 | ((cp >> 6) & 0x3F)));
        out.append(char(0x80 | (cp & 0x3F)));
    }
}

} // namespace tui
