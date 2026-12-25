#pragma once

#include "wui-slot.h"

#include <QQmlComponent>

class WuiPage;
class WuiRouter;

// A delegate that exists only while the Router's path matches `path` (plans/
// 020-wui.md §5.3): created when the route becomes active, destroyed when it stops
// — a page the user is not on costs no nodes and no bindings. A slot, like
// Repeater: it takes its place among its parent's children.
//
//   Route { path: "/";          delegate: Home {} }
//   Route { path: "/todo/:id";  delegate: Div { text: "todo " + params.id } }
//
// Captures reach the delegate as `params` (a context property, or its own
// declared `params` property); moving between two matching paths (/todo/1 ->
// /todo/2) keeps the delegate and updates `params`. Routes are independent:
// two that match both show. A delegate that navigates while it is created (a
// redirect in its Component.onCompleted) is never shown.
class WuiRoute : public WuiSlot {
    Q_OBJECT
    QML_NAMED_ELEMENT(Route)

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(QVariantMap params READ params NOTIFY paramsChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit WuiRoute(QObject* parent = nullptr);
    ~WuiRoute() override;

    QString path() const { return m_path; }
    void setPath(const QString& p);
    QQmlComponent* delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent* d);
    bool active() const { return m_item != nullptr; }
    QVariantMap params() const { return m_params; }
    // The live delegate root, or null — the sync core maps a viewer's location
    // to the subtree it projects (§9.18a).
    WuiElement* delegateItem() const { return m_item; }

    void componentComplete() override;

signals:
    void pathChanged();
    void delegateChanged();
    void activeChanged();
    void paramsChanged();

private:
    void bindRouter();
    void evaluate();
    void evaluateOnce();
    bool matches(QVariantMap* params) const;
    void drop();
    void itemDestroyed(QObject* obj) override;

    QString m_path;
    QPointer<QQmlComponent> m_delegate;
    QPointer<WuiPage> m_page;
    QPointer<WuiRouter> m_router;
    WuiElement* m_item = nullptr;
    QQmlContext* m_ctx = nullptr;
    QSet<QString> m_declared;
    QVariantMap m_params;
    bool m_complete = false;
    bool m_nested = false;         // inside another Route's delegate
    bool m_evaluating = false;
    bool m_again = false;
    bool m_reset = false;          // another delegate: the item is to be created anew
};
