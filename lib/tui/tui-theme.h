#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration>

#include "tui-style.h"

// `Theme` — the color/attribute palette layer (Tier 3 of the TUI theming
// design; see plans/done/007-tui-themes-styles.md).  An instantiable, non-visual QML
// element placed in a Screen subtree; every TuiItem has a `theme` property and
// resolves a role -> Style at paint time by walking up the item tree (nearest
// themed ancestor wins; see TuiItem::roleStyle).
//
// Host-agnostic: QObject + QtQml only, no QtGui/QtQuick, so it stays inside the
// loadable `Tui` plugin.
//
// Each role is assigned WHOLE as a plain JS map -- `{ fg: 0x88c0d0, bg: -1,
// attrs: Attr.Bold }` -- avoiding the Q_GADGET mutation-persistence quirk.
// Missing fields default to "unset" (fg/bg = -1, attrs = 0).  A `name`
// pre-loads a complete built-in palette that the explicit role maps then
// override per field.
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
    // false = isolated: unset roles fall to terminal default instead of
    // cascading to a themed ancestor (a hermetic preview).  Default true.
    Q_PROPERTY(bool inherit READ inherit WRITE setInherit NOTIFY changed)

    // Glyph roles (the chrome-character layer).  Each is a preset NAME; "" =
    // unset (cascade keeps walking, then a built-in default that matches the
    // historical hardcoded glyphs).  See tui-glyphs.h for the preset sets.
    Q_PROPERTY(QString borderStyle    READ borderStyle    WRITE setBorderStyle    NOTIFY changed)
    Q_PROPERTY(QString buttonStyle    READ buttonStyle    WRITE setButtonStyle    NOTIFY changed)
    Q_PROPERTY(QString toggleStyle    READ toggleStyle    WRITE setToggleStyle    NOTIFY changed)
    Q_PROPERTY(QString scrollbarStyle READ scrollbarStyle WRITE setScrollbarStyle NOTIFY changed)
    Q_PROPERTY(QString markerStyle    READ markerStyle    WRITE setMarkerStyle    NOTIFY changed)
    // Tri-state UTF-8 switch shared by every glyph role.  Unset (a null/absent
    // value) cascades, then auto-detects from $LANG/$LC_ALL; an explicit
    // false forces the ASCII fallback of every glyph role.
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

    // The effective Style for a role on THIS theme: explicit role map fields
    // win over the named built-in palette (per field), attrs OR-merged.  Unset
    // fields stay -1 so the tree-walk in TuiItem::roleStyle can keep cascading.
    tui::Style resolved(tui::Role role) const;

    // The preset name this theme sets for a glyph role ("" = unset, so the
    // tree-walk in TuiItem::glyphPreset keeps cascading).
    QString glyphPreset(tui::Glyph g) const { return m_glyphs[int(g)]; }

    // The unicode flag: `set` is false when this theme leaves it to cascade /
    // auto-detect; `value` is meaningful only when `set` is true.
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
