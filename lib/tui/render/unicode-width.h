#pragma once

#include <QString>
#include <QVector>
#include <cstdint>

namespace tui {

// Width in terminal cells. 0 = combining/zero-width, 1 = normal,
// 2 = wide (CJK / emoji), -1 = control/unprintable. The same in every locale.
int charWidth(uint32_t codepoint);

// The cells a character takes as it is drawn: a control character is a `?`.
inline int drawnWidth(uint32_t cp)
{
    const int w = charWidth(cp);
    return w < 0 ? 1 : w;
}
int textWidth(const QString& s);

// Decode a QString (UTF-16) into UCS-4 codepoints, joining surrogate pairs.
QVector<uint32_t> ucs4FromQString(const QString& s);

// Append one UCS-4 codepoint as UTF-8 bytes.
void appendUtf8(QByteArray& out, uint32_t cp);

} // namespace tui
