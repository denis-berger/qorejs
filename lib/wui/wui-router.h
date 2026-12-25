#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <functional>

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
// `path` is decoded; one segment that holds a `/`, `?`, `#` or `%` goes in as
// navigate("/item/" + encodeURIComponent(id)) and comes back whole as a capture.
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

    // A place in the document. `path` is encoded, in one spelling per place: it
    // is what gets compared, matched (segment by segment) and put into the
    // address bar. Empty: not known.
    struct Location {
        QString path;
        QString query;
        bool operator==(const Location&) const = default;
    };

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
    // The same for a Location::path that is not the document's: a viewer's (§9.18a).
    static bool matchesPath(const QString& pattern, const QString& path, QVariantMap* params);

    const Location& location() const { return m_loc; }
    // The browser's location (pathname + search + hash) as a place, by `mode`.
    Location locate(const QString& loc) const;
    QString hrefOf(const Location& l) const;

    // §9.18a: the union the ROUTES evaluate against — the document's path
    // plus every viewer's, deduplicated (Location::path each). Maintained by the
    // sync core (setPeerLocations); a route lives while ANY entry is on it.
    QStringList locations() const;
    void setPeerLocations(QStringList paths);
    // perViewer AND a broadcast page — what makes the union real.
    bool perViewerEffective() const;

    // The browser went there. `moved` runs once the router is there and before
    // anything reacts, so a redirect made in reaction is announced after it.
    void applyLocation(const Location& l, const std::function<void()>& moved = {});

    void classBegin() override {}
    void componentComplete() override;

signals:
    void modeChanged();
    void pathChanged();
    void perViewerChanged();
    void locationsChanged();

private:
    void go(const QString& to, bool replace);

    Mode m_mode = Hash;
    Location m_loc{QStringLiteral("/"), {}};
    QString m_path = QStringLiteral("/");       // m_loc, decoded
    QVariantMap m_query;
    bool m_perViewer = false;
    QStringList m_peerLocs;         // the union's viewer half (§9.18a)
    QPointer<WuiPage> m_page;
};
