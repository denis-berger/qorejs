#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration>

#include "tui-style.h"

// `Theme` in QML: the colors, attributes and glyphs by role. An item asks for a role when it draws,
// and the nearest theme up the tree that has it counts (TuiItem::roleStyle()).
//
// A role is assigned as a whole: { fg: 0x88c0d0, bg: -1, attrs: Attr.Bold }. What is missing is
// unset. With a `name` there is a built-in palette below the roles.
class TuiTheme : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Theme)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QVariantMap base      READ base      WRITE setBase      NOTIFY changed)
    Q_PROPERTY(QVariantMap accent    READ accent    WRITE setAccent    NOTIFY changed)
    Q_PROPERTY(QVariantMap focus     READ focus     WRITE setFocus     NOTIFY changed)
    Q_PROPERTY(QVariantMap selection READ selection WRITE setSelection NOTIFY changed)
    Q_PROPERTY(QVariantMap header    READ header    WRITE setHeader    NOTIFY changed)
    Q_PROPERTY(QVariantMap muted     READ muted     WRITE setMuted     NOTIFY changed)
    Q_PROPERTY(QVariantMap border    READ border    WRITE setBorder    NOTIFY changed)
    // false: what is unset here is not looked up further, but is as the terminal has it.
    Q_PROPERTY(bool inherit READ inherit WRITE setInherit NOTIFY changed)

    // The names of glyph sets (tui-glyphs.h). "" is unset.
    Q_PROPERTY(QString borderStyle    READ borderStyle    WRITE setBorderStyle    NOTIFY changed)
    Q_PROPERTY(QString buttonStyle    READ buttonStyle    WRITE setButtonStyle    NOTIFY changed)
    Q_PROPERTY(QString toggleStyle    READ toggleStyle    WRITE setToggleStyle    NOTIFY changed)
    Q_PROPERTY(QString scrollbarStyle READ scrollbarStyle WRITE setScrollbarStyle NOTIFY changed)
    Q_PROPERTY(QString markerStyle    READ markerStyle    WRITE setMarkerStyle    NOTIFY changed)
    // Whether glyphs may be other than ASCII. Unset (null): the next theme, and at last $LANG and
    // $LC_ALL.
    Q_PROPERTY(QVariant unicode READ unicode WRITE setUnicode NOTIFY changed)

public:
    explicit TuiTheme(QObject* parent = nullptr) : QObject(parent) {}

    QString name() const { return m_name; }
    void    setName(const QString& v);

    QVariantMap base()      const { return m_maps[int(tui::Role::Base)]; }
    QVariantMap accent()    const { return m_maps[int(tui::Role::Accent)]; }
    QVariantMap focus()     const { return m_maps[int(tui::Role::Focus)]; }
    QVariantMap selection() const { return m_maps[int(tui::Role::Selection)]; }
    QVariantMap header()    const { return m_maps[int(tui::Role::Header)]; }
    QVariantMap muted()     const { return m_maps[int(tui::Role::Muted)]; }
    QVariantMap border()    const { return m_maps[int(tui::Role::Border)]; }

    void setBase(const QVariantMap& v)      { setRole(tui::Role::Base, v); }
    void setAccent(const QVariantMap& v)    { setRole(tui::Role::Accent, v); }
    void setFocus(const QVariantMap& v)     { setRole(tui::Role::Focus, v); }
    void setSelection(const QVariantMap& v) { setRole(tui::Role::Selection, v); }
    void setHeader(const QVariantMap& v)    { setRole(tui::Role::Header, v); }
    void setMuted(const QVariantMap& v)     { setRole(tui::Role::Muted, v); }
    void setBorder(const QVariantMap& v)    { setRole(tui::Role::Border, v); }

    bool inherit() const { return m_inherit; }
    void setInherit(bool v);

    QString borderStyle()    const { return m_glyphs[int(tui::Glyph::Border)]; }
    QString buttonStyle()    const { return m_glyphs[int(tui::Glyph::Button)]; }
    QString toggleStyle()    const { return m_glyphs[int(tui::Glyph::Toggle)]; }
    QString scrollbarStyle() const { return m_glyphs[int(tui::Glyph::Scrollbar)]; }
    QString markerStyle()    const { return m_glyphs[int(tui::Glyph::Marker)]; }

    void setBorderStyle(const QString& v)    { setGlyph(tui::Glyph::Border, v); }
    void setButtonStyle(const QString& v)    { setGlyph(tui::Glyph::Button, v); }
    void setToggleStyle(const QString& v)    { setGlyph(tui::Glyph::Toggle, v); }
    void setScrollbarStyle(const QString& v) { setGlyph(tui::Glyph::Scrollbar, v); }
    void setMarkerStyle(const QString& v)    { setGlyph(tui::Glyph::Marker, v); }

    QVariant unicode() const { return m_unicode; }
    void     setUnicode(const QVariant& v);

    // A role here: field by field that of the script, else that of the palette. Both have a say in
    // attrs. What is unset stays -1, for the next theme.
    tui::Style resolved(tui::Role role) const;

    // "" if unset, for the next theme.
    QString glyphPreset(tui::Glyph g) const { return m_glyphs[int(g)]; }

    // `value` counts only if it is set here.
    bool unicodeSet() const { return !m_unicode.isNull() && m_unicode.isValid(); }
    bool unicodeValue() const { return m_unicode.toBool(); }

    // Parse a JS map into a Style. A field that is missing, or no color, is unset.
    static tui::Style parseMap(const QVariantMap& m);

signals:
    void changed();

private:
    void setRole(tui::Role role, const QVariantMap& v);
    void setGlyph(tui::Glyph g, const QString& v);
    QString     m_name;
    QVariantMap m_maps[int(tui::Role::Count)];
    tui::Style  m_explicit[int(tui::Role::Count)];
    QString     m_glyphs[int(tui::Glyph::Count)];
    QVariant    m_unicode;
    bool        m_inherit = true;
};
