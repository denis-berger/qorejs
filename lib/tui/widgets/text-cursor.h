#pragma once

#include <QString>

namespace tui {

// The cursor positions beside `pos` in a text of UTF-16 units. A character beyond
// U+FFFF, an emoji mostly, has two of them, with no position in between.
inline int positionBefore(const QString& s, int pos)
{
    const bool pair = pos >= 2 && s.at(pos - 1).isLowSurrogate() && s.at(pos - 2).isHighSurrogate();
    return pair ? pos - 2 : pos - 1;
}

inline int positionAfter(const QString& s, int pos)
{
    const bool pair = pos + 1 < s.size() && s.at(pos).isHighSurrogate() && s.at(pos + 1).isLowSurrogate();
    return pair ? pos + 2 : pos + 1;
}

} // namespace tui
