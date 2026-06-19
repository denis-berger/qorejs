#include "unicode-width.h"

#include <wchar.h>

namespace tui {

// -----------------------------------------------------------------------------

int charWidth(uint32_t codepoint)
{
    if (codepoint == 0)
        return 0;
    if (codepoint < 0x20 || codepoint == 0x7f)
        return -1;
    int w = wcwidth(static_cast<wchar_t>(codepoint));
    if (w < 0)
        return -1;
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
