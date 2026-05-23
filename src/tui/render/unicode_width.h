#pragma once

#include <QString>
#include <QVector>
#include <cstdint>

namespace tui {

// Width in terminal cells. 0 = combining/zero-width, 1 = normal,
// 2 = wide (CJK / emoji), -1 = control/unprintable. Backed by wcwidth(3);
// the locale-independent paths in glibc cover the full UCS range.
int charWidth(uint32_t codepoint);

// Decode a QString (UTF-16) into UCS-4 codepoints, joining surrogate pairs.
QVector<uint32_t> ucs4FromQString(const QString& s);

// Append one UCS-4 codepoint as UTF-8 bytes.
void appendUtf8(QByteArray& out, uint32_t cp);

} // namespace tui
