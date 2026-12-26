#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <QQmlComponent>

// `Skin` — the widget-implementation layer (Tier 2 of the TUI theming design;
// see plans/done/007-tui-themes-styles.md §"Tier 2 — Skins").  An instantiable,
// non-visual QML element that maps a widget NAME (e.g. "Button") to the
// Component that implements it.  Every widget exists twice today: a C++ type in
// the `Tui` URI (the perf skin) and a pure-QML twin in `TuiQml` (the default
// skin); a `Skin` makes that choice a first-class, runtime-resolvable object.
//
// This element ships only the data structure + resolution lookup.  The two
// consumers — a per-document load-time resolver and a per-subtree proxy — are
// later steps that both call resolve()/TuiItem::resolveSkin(); nothing here
// instantiates or swaps a widget.
//
// Host-agnostic: QObject + QtQml only, no QtGui/QtQuick, so it stays inside the
// loadable `Tui` plugin.  The default skin instance is authored in QML in the
// `TuiQml` module (DefaultSkin.qml) to keep the dependency direction
// TuiQml -> Tui (the C++ Tui module must not reference TuiQml).
class TuiSkin : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Skin)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    // Skin-on-skin inheritance: a name absent from `components` falls back to
    // `base` (which may itself chain).  A partial skin overrides only a few
    // widgets and inherits the rest.
    Q_PROPERTY(TuiSkin* base READ base WRITE setBase NOTIFY changed)
    // widget-name -> Component, assigned WHOLE as a plain JS map -- e.g.
    // `({ "Button": btnComp, "Label": lblComp })` -- mirroring how Theme
    // assigns role maps (dodging the Q_GADGET mutation quirk).  An inline
    // `Component {}` in QML *is* a QQmlComponent*, carried inside the QVariant.
    Q_PROPERTY(QVariantMap components READ components WRITE setComponents NOTIFY changed)

public:
    explicit TuiSkin(QObject* parent = nullptr) : QObject(parent) {}

    QString name() const { return m_name; }
    void    setName(const QString& v);

    TuiSkin* base() const { return m_base; }
    void     setBase(TuiSkin* v);

    QVariantMap components() const { return m_components; }
    void        setComponents(const QVariantMap& v);

    // Resolve a widget name to its implementing Component: look up `name` in
    // this skin's map, else walk the `base` chain.  Returns nullptr when no
    // skin in the chain maps `name` (the signal to use the document's own
    // type).  Guards against a cyclic base chain.
    Q_INVOKABLE QQmlComponent* resolve(const QString& name) const;

signals:
    void changed();

private:
    struct Entry {
        QPointer<QQmlComponent> component;
        QJSValue                hold;       // see js-hold.h
    };

    QString                m_name;
    QPointer<TuiSkin>      m_base;
    QJSValue               m_baseHold;
    QVariantMap            m_components;    // as assigned
    QHash<QString, Entry>  m_entries;       // what resolve() looks in
};

// -----------------------------------------------------------------------------
// What the QML of a skin sees as `host`: the widget it draws. An object and not a
// context property: Qt looks up the name of one when the host goes, and crashes if
// that is during the engine's end.
class TuiSkinHost : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* host READ host CONSTANT)

public:
    explicit TuiSkinHost(QObject* host) : m_host(host) {}
    QObject* host() const { return m_host; }

private:
    QPointer<QObject> m_host;
};
