#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariantMap>
#include <QtQmlIntegration>

class WuiPage;

// The browser's URL as state (plans/020-wui.md §5.3): `path` and `query` follow the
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
    // §9.18a: each viewer of a --broadcast document keeps its own location.
    // Effective only under broadcast (ignored otherwise); the sync core holds
    // the UNION of the viewers' locations and projects each peer's frame
    // stream to the routes it is on.
    Q_PROPERTY(bool perViewer READ perViewer WRITE setPerViewer NOTIFY perViewerChanged)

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
    bool perViewer() const { return m_perViewer; }
    void setPerViewer(bool p);

    Q_INVOKABLE void navigate(const QString& to);   // push a history entry
    Q_INVOKABLE void replace(const QString& to);    // … or replace the current one
    Q_INVOKABLE void back();
    Q_INVOKABLE QVariant match(const QString& pattern) const;   // captures, or null
    bool matches(const QString& pattern, QVariantMap* params) const;
    // `matches` against a location that is not the document's own path —
    // a viewer's (§9.18a). `loc` is a full href or a path.
    bool matchesLoc(const QString& pattern, const QString& loc, QVariantMap* params) const;

    // The location a peer is on, reduced to the path `matchesLoc` takes.
    static QString pathOf(const QString& loc);

    // §9.18a: the union the ROUTES evaluate against — the document's path
    // plus every viewer's, deduplicated. Maintained by the sync core
    // (setPeerLocations); a route lives while ANY entry is on it.
    QStringList locations() const;
    void setPeerLocations(const QStringList& paths);
    QStringList peerLocations() const { return m_peerLocs; }   // the viewer half only
    // perViewer AND a broadcast page — what makes the union real.
    bool perViewerEffective() const;

    // The browser's location (pathname + search + hash), from the sync core.
    void applyLocation(const QString& loc);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void modeChanged();
    void pathChanged();
    void perViewerChanged();
    void locationsChanged();

private:
    bool setLocation(const QString& pathAndQuery);   // true when it changed
    void go(const QString& to, bool replace);

    Mode m_mode = Hash;
    QString m_path = QStringLiteral("/");
    QVariantMap m_query;
    QString m_rawQuery;
    bool m_perViewer = false;
    QStringList m_peerLocs;         // the union's viewer half (§9.18a)
    QPointer<WuiPage> m_page;
};
