#pragma once

#include "tui/render/unicode-width.h"

#include <QString>

#include <algorithm>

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

// `pos` within the text, and not between the two units of a character.
inline int validPosition(const QString& s, int pos)
{
    pos = std::clamp(pos, 0, int(s.size()));
    const bool between = pos > 0 && pos < s.size() && s.at(pos).isLowSurrogate()
                         && s.at(pos - 1).isHighSurrogate();
    return between ? pos - 1 : pos;
}

// The position behind as many characters as there are in `typed`, at most the end: what
// they replace in overwrite mode.
inline int overwriteEnd(const QString& s, int pos, const QString& typed)
{
    for (int i = 0; i < typed.size() && pos < s.size(); i = positionAfter(typed, i))
        pos = positionAfter(s, pos);
    return pos;
}

// Cells and positions: from the position `from` to `to`, and which position is drawn at
// a cell that is counted from `from`.
inline int cellsBetween(const QString& s, int from, int to)
{
    return textWidth(s.mid(from, to - from));
}

inline int cellsAt(const QString& s, int pos)     // those of the cursor there
{
    if (pos >= s.size())
        return 1;
    return std::max(1, cellsBetween(s, pos, positionAfter(s, pos)));
}

inline int positionAtCell(const QString& s, int from, int cell)
{
    int pos = from;
    while (pos < s.size()) {
        const int next = positionAfter(s, pos);
        cell -= cellsBetween(s, pos, next);
        if (cell < 0)
            break;
        pos = next;
    }
    return pos;
}

// The first position from which all up to `to` fits in `cells`.
inline int positionToFit(const QString& s, int to, int cells)
{
    int pos = to;
    while (pos > 0) {
        const int before = positionBefore(s, pos);
        cells -= cellsBetween(s, before, pos);
        if (cells < 0)
            break;
        pos = before;
    }
    return pos;
}

} // namespace tui
