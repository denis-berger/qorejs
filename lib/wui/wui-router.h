#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <functional>

class WuiPage;

// The browser's URL as state: `path` and `query` follow the address bar, navigate() moves it from the
// document (docs/wui/README.md, Routing). One per Page, anywhere under it. Not a node.
//
// Hash mode (the default) needs nothing from the server. In path mode the browser intercepts
// same-origin links, which would reload the page and lose the session, and the host has to serve the
// shell for a deep link.
//
// The browser's location is there BEFORE the first dump (the `env` handshake). `path` is decoded; a
// segment that holds a `/`, `?`, `#` or `%` goes in as navigate("/item/" + encodeURIComponent(id))
// and comes back whole as a capture of match(). `match("/todo/:id")` returns the captures or null; a
// final "*" captures the rest.
class WuiRouter : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Router)

    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QVariantMap query READ query NOTIFY pathChanged)
    Q_PROPERTY(QString href READ href NOTIFY pathChanged)
    // Each viewer of a broadcast document keeps its own location (see WuiSync). Ignored otherwise.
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
    // The same for a Location::path that is not the document's but a viewer's.
    static bool matchesPath(const QString& pattern, const QString& path, QVariantMap* params);

    const Location& location() const { return m_loc; }
    // The browser's location (pathname + search + hash) as a place, by `mode`.
    Location locate(const QString& loc) const;
    QString hrefOf(const Location& l) const;

    // What the ROUTES are evaluated against: the document's path plus every viewer's, once each. The
    // sync core keeps it (setPeerLocations).
    QStringList locations() const;
    void setPeerLocations(QStringList paths);
    // perViewer AND a broadcast page.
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
    QStringList m_peerLocs;         // the union's viewer half
    QPointer<WuiPage> m_page;
};
