#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QSet>
#include <QVariantMap>
#include <QtQmlIntegration>

class QQmlComponent;
class QQmlContext;
class WuiElement;

// A child of an element that is not itself a node: it stands for zero or more
// delegate elements, which take its place among the host element's children
// (`Ul { Li {}  Repeater {}  Li {} }`). The browser never sees a slot, only
// its delegates. Base of Repeater (a list) and Route (zero or one, by URL).
class WuiSlot : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ANONYMOUS
public:
    explicit WuiSlot(QObject* parent = nullptr);
    ~WuiSlot() override;

    const QList<WuiElement*>& items() const { return m_items; }
    void setHost(WuiElement* host);

    void classBegin() override {}

protected:
    // A delegate in its own child context, `names` set as context properties
    // AND — for each the delegate declares itself (`required property var
    // modelData`) — as initial properties; `declared` reports which.
    WuiElement* instantiate(QQmlComponent* c, const QVariantMap& names,
                            QQmlContext** ctx, QSet<QString>* declared);
    // Remove from the host first, then delete — deferred, because a delegate
    // is usually retired from inside its OWN handler (`onClicked:
    // page.remove(modelData.id)`), and deleting an object mid-emission crashes.
    void retire(WuiElement* item, QQmlContext* ctx);
    // QQmlContext::setContextProperty(), with the name kept alive for as long as
    // the engine. Qt does not: a name nothing else uses can be freed by a garbage
    // collection that is under way, and the next one crashes on it (V4 quirk #42).
    static void setName(QQmlContext* ctx, const QString& name, const QVariant& value);
    void itemsChanged();          // the host re-expands its children
    virtual void itemDestroyed(QObject*) {}

    QList<WuiElement*> m_items;
    QPointer<WuiElement> m_host;
};
