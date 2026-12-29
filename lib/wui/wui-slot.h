#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlParserStatus>
#include <QSet>
#include <QVariantMap>
#include <QtQmlIntegration>

class QQmlContext;
class WuiElement;

// A child of an element that is not a node itself: it stands for zero or more delegates, which take
// its place among the children. Base of Repeater (a list) and Route (zero or one, by URL).
class WuiSlot : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ANONYMOUS
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")
public:
    explicit WuiSlot(QObject* parent = nullptr);
    ~WuiSlot() override;

    QQmlComponent* delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent* d);

    const QList<WuiElement*>& items() const { return m_items; }
    void setHost(WuiElement* host);

    void classBegin() override {}

signals:
    void delegateChanged();

protected:
    // Brings the delegates up to date, not before the slot is complete. Creating one or running its
    // bindings can change what they depend on: applied right after the pass, never in the middle.
    void update();
    virtual void updateOnce() = 0;
    // For a destructor, first of all: from ~QObject on this is no longer a slot, and the host casts
    // its slots when it expands them.
    void leaveHost();
    // A delegate in a child context of its own, with `names` as context properties AND, for each one
    // it declares itself, as initial properties; `declared` says which.
    WuiElement* instantiate(QQmlComponent* c, const QVariantMap& names,
                            QQmlContext** ctx, QSet<QString>* declared);
    // Taken from the host at once, deleted later: a delegate is usually retired from inside its OWN
    // handler (`onClicked: page.remove(modelData.id)`), and deleting an object mid-emission crashes.
    void retire(WuiElement* item, QQmlContext* ctx);
    // QQmlContext::setContextProperty(), with the name kept alive for as long as the engine. Qt does
    // not: a name nothing else uses can be freed by a garbage collection that is under way, and the
    // next one crashes on it (V4 quirk #42).
    static void setName(QQmlContext* ctx, const QString& name, const QVariant& value);
    void itemsChanged();          // the host re-expands its children
    virtual void itemDestroyed(QObject*) {}

    QList<WuiElement*> m_items;
    QPointer<QQmlComponent> m_delegate;
    bool m_complete = false;
    bool m_reset = false;          // for updateOnce(): nothing that is there may stay

private:
    QPointer<WuiElement> m_host;
    bool m_updating = false;
    bool m_again = false;
};
