#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration>

#include "tui_style.h"

// `Theme` — the color/attribute palette layer (Tier 3 of the TUI theming
// design; see plans/tui-themes-styles.md).  An instantiable, non-visual QML
// element placed in a Screen subtree; every TuiItem has a `theme` property and
// resolves a role -> Style at paint time by walking up the item tree (nearest
// themed ancestor wins; see TuiItem::roleStyle).
//
// Host-agnostic: QObject + QtQml only, no QtGui/QtQuick, so it stays inside the
// loadable `Tui` plugin.
//
// Each role is assigned WHOLE as a plain JS map -- `{ fg: 0x88c0d0, bg: -1,
// attrs: Tui.Attr.Bold }` -- avoiding the Q_GADGET mutation-persistence quirk.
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

    // The effective Style for a role on THIS theme: explicit role map fields
    // win over the named built-in palette (per field), attrs OR-merged.  Unset
    // fields stay -1 so the tree-walk in TuiItem::roleStyle can keep cascading.
    tui::Style resolved(tui::Role role) const;

signals:
    void changed();

private:
    void setRole(tui::Role role, const QVariantMap& v);
    // Parse a JS map into a Style (missing fields -> unset).
    static tui::Style parseMap(const QVariantMap& m);

    QString     m_name;
    QVariantMap m_maps[int(tui::Role::Count)];
    tui::Style  m_explicit[int(tui::Role::Count)];
    bool        m_inherit = true;
};
