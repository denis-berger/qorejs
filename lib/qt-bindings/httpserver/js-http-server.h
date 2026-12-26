#pragma once

#include <QHash>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QTcpServer>
#include <QtQmlIntegration>

#include <functional>
#include <optional>
#include <utility>
#include "gc-pin.h"
#include "js-call.h"
#include "static-files.h"

class EventTracker;
class HttpAnswer;
class HttpConnection;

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
// converts the return value into a QHttpServerResponse.
//
// A route functor runs on the server's owner thread, which is the engine (main)
// thread — safe to touch V4. Handlers may be synchronous (return a value that
// converts to a response) OR asynchronous: a handler returning a JS Promise
// keeps the connection open until it settles.
//
// Qt 6.8 dropped the convenience `QHttpServer::listen()`; the only transport
// path is `QAbstractHttpServer::bind(QTcpServer*)`. So listen() owns a
// QTcpServer, listens it, and binds it to the wrapped QHttpServer.
class JsHttpServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HttpServer)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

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
    // res.write(chunk), res.end(chunk?), res.bytesToWrite(), and the signals
    // closed (the client left) and bytesWritten. Chunks may be written across
    // event-loop turns (e.g. from timers), so the connection streams
    // incrementally. `<arg>` path captures arrive as extra handler args after res +
    // on req.params, as in route(). `method` as in route().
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

    // Serves files under `rootDir` to GET and HEAD for any request path at or
    // below `urlPrefix` (default "/") that no explicit route claimed. Auto-mime; a
    // directory request serves index.html. A file outside rootDir (canonical-prefix
    // check) counts as missing. Runs as the server's missing-handler, so explicit
    // routes win; multiple mounts stack (checked most-recent first).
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
    // The certificate file may hold a chain, own certificate first: all of it is
    // sent. Returns 0 on any load/listen failure (a warning names the cause).
    Q_INVOKABLE quint16 listenTls(const QString& certFile,
                                  const QString& keyFile,
                                  const QString& host = QStringLiteral("0.0.0.0"),
                                  int port = 0,
                                  const QString& keyAlgo = QStringLiteral("rsa"),
                                  const QString& passphrase = QString());

    // What a client may make this server hold in memory, in bytes; -1 = no limit.
    //
    // A larger request body is answered 413 (Qt's own limit since 6.11, enforced
    // here before that; default 32 MiB as there).
    Q_INVOKABLE void   setMaximumBodySize(qint64 bytes);
    Q_INVOKABLE qint64 maximumBodySize() const { return m_maximumBodySize; }
    // Seconds a connection may stay without a request, or without its answer being
    // read; -1 = no limit. Default 60 (Qt has the setting since 6.10, with 15).
    // WebSockets and requests a handler still works on do not count.
    Q_INVOKABLE void setKeepAliveTimeout(int seconds);
    Q_INVOKABLE int  keepAliveTimeout() const { return m_keepAlive < 0 ? -1 : m_keepAlive / 1000; }
    // A larger WebSocket message ends its connection with 1009. For sockets
    // accepted from now on; default 32 MiB.
    Q_INVOKABLE void   setMaxAllowedIncomingMessageSize(qint64 bytes) { m_maximumMessage = bytes; }
    Q_INVOKABLE qint64 maxAllowedIncomingMessageSize() const { return m_maximumMessage; }
    // A WebSocket peer that has left more than this unread when something is sent
    // to it is dropped (`closed` with 1008). For sockets accepted from now on; no
    // limit by default, since a script may well queue a large transfer.
    Q_INVOKABLE void   setMaximumBacklog(qint64 bytes) { m_maximumBacklog = bytes; }
    Q_INVOKABLE qint64 maximumBacklog() const { return m_maximumBacklog; }

    // Optional gate on the WebSocket UPGRADE — the auth seam. `fn(req)` receives
    // the same request object a route handler gets (method/path/url/query/
    // headers; there is no body at upgrade time). Return false or {status,
    // reason} to refuse; anything else (including undefined) accepts. A handler
    // that throws, whatever it throws, refuses — fail closed. So does a Promise:
    // the answer is needed at once.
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
    // How a route answers: a whole response, or `res` to write to.
    enum class Kind { Whole, Stream };

    // Checks the arguments of route()/stream() and registers a functor that
    // captures as many leading QString path segments as the path has `<arg>`
    // placeholders (Qt binds them to the functor's leading params, before the
    // request). The count is a compile-time matter, hence routeN per arity.
    bool addRoute(Kind kind, const QString& method, const QString& path,
                  const QJSValue& handler);
    static constexpr int kMaxCaptures = 8;
    template <std::size_t... I>
    bool routeN(Kind kind, QHttpServerRequest::Method method, const QString& path,
                const QJSValue& handler, std::index_sequence<I...>);

    // Every request comes through one of these. `answer` calls the handler and
    // answers with what it returns, now or when its Promise settles.
    void dispatch(Kind kind, const QJSValue& handler, const QHttpServerRequest& request,
                  QHttpServerResponder&& responder, const QStringList& params);
    void answer(const QJSValue& handler, const QHttpServerRequest& request,
                HttpAnswer&& to, const QStringList& params = {});
    void answerStream(const QJSValue& handler, const QHttpServerRequest& request,
                      HttpAnswer&& to, const QStringList& params);
    void answerUnrouted(const QHttpServerRequest& request, HttpAnswer&& to);

    // The request as the first handler argument, the captures as the others.
    QJSValueList handlerArgs(const QHttpServerRequest& request, const QStringList& params);
    QJSValue requestObject(const QHttpServerRequest& request, const QStringList& params);
    JsOutcome call(const QJSValue& fn, const QJSValueList& args);
    // Calls back when `promise` settles, unless its client has left by then.
    void whenSettled(const QJSValue& promise, HttpConnection* connection,
                     std::function<void(const QJSValue&)> fulfilled,
                     std::function<void(const QJSValue&)> rejected);

    static QHttpServerRequest::Method methodFromString(const QString& method, bool& ok);
    static QString methodToString(QHttpServerRequest::Method m);
    bool typeError(const QString& message);     // throws; returns false

    void installWebSocketDispatch();
    void dispatchWebSocket();

    // Accepted connections, by HttpConnection::keyOf().
    void addConnection(QTcpSocket* socket);
    bool makeRoom();
    void applyConfiguration();
    HttpConnection* arrived(const QHttpServerRequest& request);
    bool refuseTooLarge(const QHttpServerRequest& request, HttpAnswer& to) const;
    quint16 startListening(QTcpServer* server, const QString& host, quint16 port);

    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;

    QHttpServer* m_server;   // heap, parented to this (Qt owns it)
    // One listener per transport, made on first use and kept: Qt takes a listener
    // over for good, and a closed one can listen again.
    QTcpServer*  m_plain = nullptr;
    QTcpServer*  m_tls   = nullptr;
    QTcpServer*  m_tcp   = nullptr;     // the one in use
    QHash<QString, HttpConnection*> m_connections;
    QList<HttpConnection*>          m_fresh;      // not yet seen by Qt

    QList<StaticMount>       m_mounts;      // newest first
    QHash<QString, QJSValue> m_wsHandlers;  // by exact request path
    QJSValue                 m_wsAuth;      // optional upgrade gate (see setWebSocketAuth)
    bool                     m_wsInstalled = false;

    qint64 m_maximumBodySize;
    int    m_keepAlive = 60 * 1000;      // ms, -1 = no limit
    bool   m_toldFull  = false;
    qint64 m_maximumMessage;
    qint64 m_maximumBacklog = -1;

    std::optional<JsCaller> m_caller;
    QJSValue                m_attach;       // hooks a PromiseWatch to a promise

    bool  m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
