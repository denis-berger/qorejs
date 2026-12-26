#include "tui-theme.h"

#include "tui/render/cell-buffer.h"  // tui::AttrBold / AttrDim

#include <algorithm>
#include <iterator>

// -----------------------------------------------------------------------------

namespace {

using tui::Role;
using tui::Style;

constexpr int kRoleCount = int(Role::Count);

// One built-in palette: a Style per role, indexed by Role.  Unset fields stay
// -1 / 0 so a partial palette still cascades to an ancestor theme.
struct Palette {
    const char* name;
    Style roles[kRoleCount];
};

// Order matches the Role enum: Base, Accent, Focus, Selection, Header, Muted,
// Border.  attrs use tui::CellAttr (AttrBold = 1, AttrDim = 2).
const Palette kPalettes[] = {
    { "dark", {
        /*Base*/      {0xd0d0d0, 0x1c1c1c, 0},
        /*Accent*/    {0x5fafff, -1,       0},
        /*Focus*/     {-1,       0x3a3a3a, 0},
        /*Selection*/ {0xffffff, 0x005f87, 0},
        /*Header*/    {0xffffff, -1,       tui::AttrBold},
        /*Muted*/     {0x808080, -1,       tui::AttrDim},
        /*Border*/    {0x808080, -1,       0},
    }},
    { "light", {
        {0x303030, 0xeeeeee, 0},
        {0x005fd7, -1,       0},
        {-1,       0xc6c6c6, 0},
        {0xffffff, 0x005fd7, 0},
        {0x000000, -1,       tui::AttrBold},
        {0x9e9e9e, -1,       tui::AttrDim},
        {0x9e9e9e, -1,       0},
    }},
    { "nord", {
        {0xd8dee9, 0x2e3440, 0},
        {0x88c0d0, -1,       0},
        {-1,       0x434c5e, 0},
        {0xeceff4, 0x5e81ac, 0},
        {0x88c0d0, -1,       tui::AttrBold},
        {0x4c566a, -1,       tui::AttrDim},
        {0x4c566a, -1,       0},
    }},
    { "dracula", {
        {0xf8f8f2, 0x282a36, 0},
        {0xbd93f9, -1,       0},
        {-1,       0x44475a, 0},
        {0xf8f8f2, 0x44475a, 0},
        {0xff79c6, -1,       tui::AttrBold},
        {0x6272a4, -1,       tui::AttrDim},
        {0x6272a4, -1,       0},
    }},
    { "gruvbox", {
        {0xebdbb2, 0x282828, 0},
        {0xfabd2f, -1,       0},
        {-1,       0x3c3836, 0},
        {0xfbf1c7, 0x504945, 0},
        {0xfabd2f, -1,       tui::AttrBold},
        {0x928374, -1,       tui::AttrDim},
        {0x665c54, -1,       0},
    }},
    { "catppuccin", {
        {0xcdd6f4, 0x1e1e2e, 0},
        {0x89b4fa, -1,       0},
        {-1,       0x313244, 0},
        {0xcdd6f4, 0x45475a, 0},
        {0xf5c2e7, -1,       tui::AttrBold},
        {0x6c7086, -1,       tui::AttrDim},
        {0x585b70, -1,       0},
    }},
};

// -----------------------------------------------------------------------------

Style builtinStyle(const QString& name, Role role)
{
    if (name.isEmpty())
        return {};
    for (const Palette& p : kPalettes)
        if (name == QLatin1String(p.name))
            return p.roles[int(role)];
    return {};
}

} // namespace

// -----------------------------------------------------------------------------

void TuiTheme::setName(const QString& v)
{
    if (m_name == v)
        return;
    m_name = v;
    const bool known = v.isEmpty() || std::any_of(std::begin(kPalettes), std::end(kPalettes),
        [&](const Palette& p) { return v == QLatin1String(p.name); });
    if (!known)
        qWarning("Tui.Theme: no built-in theme \"%s\"", qPrintable(v));
    emit changed();
}

// -----------------------------------------------------------------------------

void TuiTheme::setInherit(bool v)
{
    if (m_inherit == v)
        return;
    m_inherit = v;
    emit changed();
}

// -----------------------------------------------------------------------------

void TuiTheme::setGlyph(tui::Glyph g, const QString& v)
{
    int i = int(g);
    if (m_glyphs[i] == v)
        return;
    m_glyphs[i] = v;
    emit changed();
}

// -----------------------------------------------------------------------------

void TuiTheme::setUnicode(const QVariant& v)
{
    if (m_unicode == v)
        return;
    m_unicode = v;
    emit changed();
}

// -----------------------------------------------------------------------------

void TuiTheme::setRole(tui::Role role, const QVariantMap& v)
{
    int i = int(role);
    if (m_maps[i] == v)
        return;
    m_maps[i] = v;
    m_explicit[i] = parseMap(v);
    emit changed();
}

// -----------------------------------------------------------------------------

// A color as a number, or as text: "#rrggbb" or "#rgb". -1 (unset, the next theme
// decides) for anything else, `null` and `undefined` too: they are not black.
static int colorFrom(const QVariant& v)
{
    if (v.typeId() != QMetaType::QString)
        return v.canConvert<int>() && !v.isNull() ? v.toInt() : -1;
    QString s = v.toString();
    bool ok = false;
    if (!s.startsWith(QLatin1Char('#'))) {
        const int n = s.toInt(&ok);
        if (ok)
            return n;
    }
    if (s.size() == 4)
        s = QStringLiteral("#%1%1%2%2%3%3").arg(s.at(1)).arg(s.at(2)).arg(s.at(3));
    const int rgb = s.size() == 7 ? QStringView(s).mid(1).toInt(&ok, 16) : 0;
    if (ok)
        return rgb;
    qWarning("Tui.Theme: \"%s\" is no color (0xrrggbb or \"#rrggbb\")", qPrintable(v.toString()));
    return -1;
}

// -----------------------------------------------------------------------------

tui::Style TuiTheme::parseMap(const QVariantMap& m)
{
    tui::Style s;
    s.fg = colorFrom(m.value(QStringLiteral("fg")));
    s.bg = colorFrom(m.value(QStringLiteral("bg")));
    const QVariant attrs = m.value(QStringLiteral("attrs"));
    if (attrs.canConvert<int>() && !attrs.isNull())
        s.attrs = attrs.toInt();
    return s;
}

// -----------------------------------------------------------------------------

tui::Style TuiTheme::resolved(tui::Role role) const
{
    const tui::Style& ex = m_explicit[int(role)];
    tui::Style bi = builtinStyle(m_name, role);
    tui::Style out;
    out.fg    = ex.fg >= 0 ? ex.fg : bi.fg;
    out.bg    = ex.bg >= 0 ? ex.bg : bi.bg;
    out.attrs = ex.attrs | bi.attrs;
    return out;
}
