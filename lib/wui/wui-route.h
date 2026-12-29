#pragma once

#include "wui-slot.h"

class WuiPage;
class WuiRouter;

// A delegate that exists only while the Router's path matches `path`: a page the user is not on costs
// no nodes and no bindings. A slot, like Repeater.
//
// Captures reach the delegate as `params` (a context property, or one it declares itself). Moving
// between two matching paths (/todo/1 -> /todo/2) keeps the delegate and updates `params`. Routes are
// independent: two that match both show. A delegate that navigates while it is created (a redirect in
// its Component.onCompleted) is never shown.
class WuiRoute : public WuiSlot {
    Q_OBJECT
    QML_NAMED_ELEMENT(Route)

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(QVariantMap params READ params NOTIFY paramsChanged)

public:
    explicit WuiRoute(QObject* parent = nullptr);
    ~WuiRoute() override;

    QString path() const { return m_path; }
    void setPath(const QString& p);
    bool active() const { return m_item != nullptr; }
    QVariantMap params() const { return m_params; }

    void componentComplete() override;

signals:
    void pathChanged();
    void activeChanged();
    void paramsChanged();

private:
    void bindRouter();
    void updateOnce() override;
    bool matches(QVariantMap* params) const;
    void drop();
    void itemDestroyed(QObject* obj) override;

    QString m_path;
    QPointer<WuiPage> m_page;
    QPointer<WuiRouter> m_router;
    WuiElement* m_item = nullptr;
    QQmlContext* m_ctx = nullptr;
    QSet<QString> m_declared;
    QVariantMap m_params;
    bool m_nested = false;         // inside another Route's delegate
};
