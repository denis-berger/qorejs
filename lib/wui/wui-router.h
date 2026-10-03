#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariantMap>
#include <QtQmlIntegration>

class WuiPage;

// The browser's URL as state (plans/wui.md §5.3): `path` and `query` follow the
// address bar — links, the back/forward buttons, a reload or a pasted deep link
// — and `navigate()` moves it from the document. One per Page, anywhere under
// it. Not a node.
//
//   Router { id: router }                       // #/active  -> path "/active"
//   Router { id: router; mode: Router.Path }    // /active   -> path "/active"
//
// Hash mode (the default) needs nothing from the server. Path mode makes the
// browser intercept same-origin links (a plain `A { href: "/settings" }` would
// otherwise reload the page and lose the session), and needs the host to serve
// the shell for a deep link — `--serve-web` does.
//
// The browser's location reaches the document BEFORE the first dump (the
// `env` handshake), so a deep link's first paint is already the right page.
// `match(pattern)` tests the current path: "/todo/:id" captures `id`, a final
// "*" captures the rest; it returns the captures or null. `Route` is built on it.
class WuiRouter : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Router)

    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QVariantMap query READ query NOTIFY pathChanged)
    Q_PROPERTY(QString href READ href NOTIFY pathChanged)

public:
    enum Mode { Hash, Path };
    Q_ENUM(Mode)

    explicit WuiRouter(QObject* parent = nullptr);
    ~WuiRouter() override;

    Mode mode() const { return m_mode; }
    void setMode(Mode m);
    QString path() const { return m_path; }
    QVariantMap query() const { return m_query; }
    QString href() const;           // what the address bar shows for this location

    Q_INVOKABLE void navigate(const QString& to);   // push a history entry
    Q_INVOKABLE void replace(const QString& to);    // … or replace the current one
    Q_INVOKABLE void back();
    Q_INVOKABLE QVariant match(const QString& pattern) const;   // captures, or null
    bool matches(const QString& pattern, QVariantMap* params) const;

    // The browser's location (pathname + search + hash), from the sync core.
    void applyLocation(const QString& loc);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void modeChanged();
    void pathChanged();

private:
    bool setLocation(const QString& pathAndQuery);   // true when it changed
    void go(const QString& to, bool replace);

    Mode m_mode = Hash;
    QString m_path = QStringLiteral("/");
    QVariantMap m_query;
    QString m_rawQuery;
    QPointer<WuiPage> m_page;
};
