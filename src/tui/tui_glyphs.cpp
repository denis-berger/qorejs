#include "tui_glyphs.h"

#include <QByteArray>

namespace tui {

// -----------------------------------------------------------------------------

BorderGlyphs borderGlyphs(const QString& preset, bool unicode)
{
    using B = BorderGlyphs;
    const B ascii  {U'+', U'+', U'+', U'+', U'-', U'|'};
    const B none   {U' ', U' ', U' ', U' ', U' ', U' '};
    if (preset == QLatin1String("none"))
        return none;
    if (preset == QLatin1String("ascii"))
        return ascii;
    if (!unicode)
        return ascii;
    if (preset == QLatin1String("double"))
        return {U'╔', U'╗', U'╚', U'╝', U'═', U'║'};
    if (preset == QLatin1String("rounded"))
        return {U'╭', U'╮', U'╰', U'╯', U'─', U'│'};
    if (preset == QLatin1String("thick"))
        return {U'┏', U'┓', U'┗', U'┛', U'━', U'┃'};
    return {};  // single (the struct default)
}

// -----------------------------------------------------------------------------

QString buttonOpen(const QString& preset, bool unicode)
{
    if (unicode) {
        if (preset == QLatin1String("arrows"))
            return QStringLiteral("❮");
        if (preset == QLatin1String("guillemets"))
            return QStringLiteral("«");
    }
    if (preset == QLatin1String("angles"))
        return QStringLiteral("<");
    return QStringLiteral("[");
}

// -----------------------------------------------------------------------------

QString buttonClose(const QString& preset, bool unicode)
{
    if (unicode) {
        if (preset == QLatin1String("arrows"))
            return QStringLiteral("❯");
        if (preset == QLatin1String("guillemets"))
            return QStringLiteral("»");
    }
    if (preset == QLatin1String("angles"))
        return QStringLiteral(">");
    return QStringLiteral("]");
}

// -----------------------------------------------------------------------------

QString toggleOn(const QString& preset, bool unicode)
{
    if (preset == QLatin1String("parens"))
        return unicode ? QStringLiteral("(•)") : QStringLiteral("(x)");
    if (preset == QLatin1String("boxes"))
        return unicode ? QStringLiteral("[■]") : QStringLiteral("[x]");
    return unicode ? QStringLiteral("[✓]") : QStringLiteral("[x]");  // brackets
}

// -----------------------------------------------------------------------------

QString toggleOff(const QString& preset, bool /*unicode*/)
{
    if (preset == QLatin1String("parens"))
        return QStringLiteral("( )");
    return QStringLiteral("[ ]");  // brackets, boxes
}

// -----------------------------------------------------------------------------

uint32_t scrollbarThumb(const QString& preset, bool unicode)
{
    if (preset == QLatin1String("pipe"))
        return U'|';
    if (!unicode)
        return U'|';
    if (preset == QLatin1String("full-block"))
        return U'█';
    return U'▐';  // half-block
}

// -----------------------------------------------------------------------------

uint32_t leftBlock(int eighths)
{
    if (eighths <= 0)
        return U' ';
    if (eighths >= 8)
        return U'█';
    return 0x2590 - uint32_t(eighths);  // 1→▏(258F) .. 7→▉(2589)
}

// -----------------------------------------------------------------------------

QString marker(const QString& preset, bool unicode)
{
    if (unicode && preset == QLatin1String("arrow"))
        return QStringLiteral("→");
    if (preset == QLatin1String("star"))
        return QStringLiteral("*");
    return QStringLiteral(">");  // chevron (also the arrow ascii fallback)
}

// -----------------------------------------------------------------------------

bool detectUnicodeFromEnv()
{
    for (const char* var : {"LC_ALL", "LC_CTYPE", "LANG"}) {
        QByteArray v = qgetenv(var);
        if (v.isEmpty())
            continue;
        QByteArray low = v.toLower();
        return low.contains("utf-8") || low.contains("utf8");
    }
    return false;
}

} // namespace tui
