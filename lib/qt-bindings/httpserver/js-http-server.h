#pragma once

#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QFuture>
#include <QObject>
#include <QTcpServer>
#include <QJSValue>
#include <QHash>
#include <QStringList>
#include <QtQmlIntegration>

#include <utility>
#include "gc-pin.h"

class EventTracker;
class QQmlEngine;

// JS-facing QHttpServer wrapper (composition — QHttpServer is `final`, so unlike
// JsTcpServer we can't subclass it; cf. quirk #19 for the QDBusInterface analog).
// One `.so`, two doors:
//   - JS:   `const Http = require('qore:httpserver'); const s = new Http.HttpServer()`
//   - QML:  `import Qore.HttpServer`  ->  `HttpServer { ... }`
//
// Qt's `route(path, method, functor)` is templated on a C++ functor type, so JS
// can't hand one in directly. This wrapper owns a fixed C++ signature and
// forwards: it stashes the JS handler (captured by value in the route functor)
// and, per request, builds a plain JS request object, calls the handler, and
// converts the return value into a QHttpServerResponse. The idiom mirrors
// DbusSignalRelay (`lib/qt-bindings/dbus/js-dbus-interface.cpp`) — a C++ object
// holding a QJSValue callback + the engine pointer, invoked from an external
// event.
//
// A route functor runs on the server's owner thread, which is the engine (main)
// thread — safe to touch V4. Handlers may be synchronous (return a value that
// converts to a response) OR asynchronous: a handler returning a JS Promise
// keeps the connection open, its route functor returns a pending
// QFuture<QHttpServerResponse> that settles when the Promise does (see
// dispatch()/HttpAsyncResolver in the .cpp).
//
// Qt 6.8 dropped the convenience `QHttpServer::listen()`; the only transport
// path is `QAbstractHttpServer::bind(QTcpServer*)`. So listen() owns a
// QTcpServer, listens it, and binds it to the wrapped QHttpServer.
class JsHttpServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HttpServer)

    friend class HttpAsyncResolver;

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }
    static void setEngine(QQmlEngine* e)    { s_engine = e; }

    Q_INVOKABLE explicit JsHttpServer(QObject* parent = nullptr);
    ~JsHttpServer() override;

    // Generic route registration. `method` is one of
    // GET|POST|PUT|DELETE|PATCH|HEAD|OPTIONS|ANY (case-insensitive).
    Q_INVOKABLE bool route(const QString& method,
                           const QString& pathPattern,
                           const QJSValue& handler);

    // Verb conveniences. (`delete` is a JS reserved word, so the DELETE
    // convenience is exposed as `del`.)
    Q_INVOKABLE bool get(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool post(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool put(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool del(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool patch(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool head(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool options(const QString& path, const QJSValue& handler);

    // Streaming route: the handler is called handler(req, res) where `res` is a
    // chunked-transfer responder — res.writeHead(status, type|headers),
    // res.write(chunk), res.end(chunk?). Chunks may be written across event-loop
    // turns (e.g. from timers), so the connection streams incrementally. `<arg>`
    // path captures arrive as extra handler args after res + on req.params, as in
    // route(). `method` as in route().
    Q_INVOKABLE bool stream(const QString& method,
                            const QString& path,
                            const QJSValue& handler);

    // Registers a WebSocket endpoint at `path` (exact match, no captures). When
    // a client upgrades on that path, `handler(socket)` is called with a JS
    // socket wrapper exposing send()/close() and message/binaryMessage/closed
    // signals (connect via Qt's `.connect`). Returns false if `handler` isn't a
    // function. The first ws() call installs the upgrade verifier + connection
    // dispatch on the wrapped QHttpServer.
    Q_INVOKABLE bool ws(const QString& path, const QJSValue& handler);

    // Serves files under `rootDir` for any request path beginning with
    // `urlPrefix` (default "/") that no explicit route claimed. Auto-mime via
    // QHttpServerResponse::fromFile; a directory request serves index.html.
    // Path-traversal outside rootDir is refused (canonical-prefix check).
    // Registered as the server's missing-handler, so explicit routes win;
    // multiple mounts stack (checked most-recent first).
    // `fallback` (a file under rootDir) is the single-page-app fallback: a GET
    // under the prefix that no mount has a file for, from a browser navigating
    // (Accept: text/html), gets that file instead of a 404 — a deep link to a
    // client-routed path. A missing script or stylesheet still 404s.
    // `fallback` may instead be a function: it answers those navigations like a
    // route handler (handler(req), same return contract, sync or Promise) — a
    // page rendered per request (the Wui host's server-side first paint).
    Q_INVOKABLE void serveStatic(const QString& rootDir,
                                 const QString& urlPrefix = QStringLiteral("/"),
                                 const QJSValue& fallback = QJSValue());

    // Binds a fresh QTcpServer on host:port (0 = any available) and returns the
    // bound port. Retains the auto-quit tracker while listening.
    Q_INVOKABLE quint16 listen(const QString& host = QStringLiteral("0.0.0.0"),
                               int port = 0);

    // Like listen(), but over TLS: binds a QSslServer configured with the PEM
    // certificate + private key at the given paths. `keyAlgo` is one of
    // rsa|ec|dsa (default rsa); `passphrase` decrypts an encrypted key.
    // Returns 0 on any load/listen failure (a warning names the cause).
    Q_INVOKABLE quint16 listenTls(const QString& certFile,
                                  const QString& keyFile,
                                  const QString& host = QStringLiteral("0.0.0.0"),
                                  int port = 0,
                                  const QString& keyAlgo = QStringLiteral("rsa"),
                                  const QString& passphrase = QString());
    // Optional gate on the WebSocket UPGRADE — the auth seam. `fn(req)` receives
    // the same request object a route handler gets (method/path/url/query/
    // headers; there is no body at upgrade time). Return false or {status,
    // reason} to refuse; anything else (including undefined) accepts. A handler
    // that throws refuses — fail closed.
    //
    // Refusing here is the cheapest possible refusal: no socket wrapper, no
    // engine, no Session ever exists for an unauthenticated peer. Path routing
    // still comes first — an unregistered path is passed to the next verifier
    // (default deny) without consulting this hook.
    Q_INVOKABLE void setWebSocketAuth(const QJSValue& fn);

    Q_INVOKABLE void close();
    Q_INVOKABLE bool isListening() const;
    Q_INVOKABLE quint16 serverPort() const;

private:
    bool addRoute(QHttpServerRequest::Method method,
                  const QString& pathPattern,
                  const QJSValue& handler);

    // Registers a route whose functor captures `sizeof...(I)` leading QString
    // path segments (Qt binds `<arg>` placeholders to the functor's leading
    // params, before the request). The captures flow to dispatch() as a list.
    // Instantiated per placeholder count by addRoute()'s arity switch.
    static constexpr int kMaxCaptures = 8;
    template <std::size_t... I>
    bool routeN(QHttpServerRequest::Method method,
                const QString& pathPattern,
                const QJSValue& handler,
                std::index_sequence<I...>);

    bool addStreamRoute(QHttpServerRequest::Method method,
                        const QString& path,
                        const QJSValue& handler);

    // Streaming analog of routeN: captures `sizeof...(I)` leading QString
    // segments before the injected request + responder.
    template <std::size_t... I>
    bool streamRouteN(QHttpServerRequest::Method method,
                      const QString& path,
                      const QJSValue& handler,
                      std::index_sequence<I...>);

    // Builds a plain JS request object and calls the handler; converts the
    // return value into an HTTP response. Runs on the server's owner thread.
    // Always returns a QFuture: sync handlers yield an already-finished future,
    // a Promise-returning handler yields a pending one (async bridge).
    // `params` are the captured path segments (empty for a static path).
    QFuture<QHttpServerResponse> dispatch(const QJSValue& handler,
                                          const QHttpServerRequest& req,
                                          const QStringList& params = {});

    QJSValue buildRequestObject(const QHttpServerRequest& req,
                                const QStringList& params);
    QHttpServerResponse buildResponse(const QJSValue& result);

    static QHttpServerRequest::Method methodFromString(const QString& method, bool& ok);
    static QString methodToString(QHttpServerRequest::Method m);

    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    static thread_local QQmlEngine*   s_engine;

    // (urlPrefix, rootDir) static mounts, newest first; served by the
    // missing-handler once serveStatic() installs it.
    void installMissingHandler();
    struct StaticMount { QString prefix, root, fallback; QJSValue fallbackFn; };
    QList<StaticMount> m_staticMounts;
    bool m_missingHandlerInstalled = false;

    // WebSocket endpoints, keyed by exact request path. Installed lazily on the
    // first ws() call (verifier + newWebSocketConnection dispatch).
    void installWebSocketDispatch();
    void dispatchWebSocket();
    QHash<QString, QJSValue> m_wsHandlers;
    QJSValue                 m_wsAuth;      // optional upgrade gate (see setWebSocketAuth)
    bool m_wsInstalled = false;

    QHttpServer* m_server;   // heap, parented to this (Qt owns it)
    QTcpServer*  m_tcp = nullptr;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
    quint64 m_reqSeq = 0;    // monotonic, names per-request async temp globals
};
