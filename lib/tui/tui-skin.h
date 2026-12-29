#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <QQmlComponent>

// `Skin` in QML: which Component draws the widget of a name, "Button" for one. The nearest one up
// the tree counts (TuiItem::resolveSkin()). A widget without an entry draws itself in C++. The
// default skin is in QML, in the module TuiQml, which needs this one and not the other way round.
class TuiSkin : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Skin)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    // Where a name is looked up that is not in `components`.
    Q_PROPERTY(TuiSkin* base READ base WRITE setBase NOTIFY changed)
    // { "Button": btnComp, "Label": lblComp }, assigned as a whole.
    Q_PROPERTY(QVariantMap components READ components WRITE setComponents NOTIFY changed)

public:
    explicit TuiSkin(QObject* parent = nullptr) : QObject(parent) {}

    QString name() const { return m_name; }
    void    setName(const QString& v);

    TuiSkin* base() const { return m_base; }
    void     setBase(TuiSkin* v);

    QVariantMap components() const { return m_components; }
    void        setComponents(const QVariantMap& v);

    // The Component for a name, here or in `base`. Null if there is none.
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
