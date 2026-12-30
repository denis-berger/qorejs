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

// QHttpServer for scripts. A route of Qt is a template over a C++ functor, so this has one functor
// of its own per route: it makes a plain request object, calls the script's handler and turns what
// that returns, now or by a Promise, into the response. All of it runs on the engine's thread.
class JsHttpServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HttpServer)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsHttpServer(QObject* parent = nullptr);
    ~JsHttpServer() override;

    // `method`: GET, POST, PUT, DELETE, PATCH, HEAD, OPTIONS or ANY, in any case.
    Q_INVOKABLE bool route(const QString& method,
                           const QString& pathPattern,
                           const QJSValue& handler);

    // `del`, since `delete` is a reserved word in JS.
    Q_INVOKABLE bool get(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool post(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool put(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool del(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool patch(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool head(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool options(const QString& path, const QJSValue& handler);

    // The handler gets (req, res, ...captures) and writes to `res`, a HttpStreamResponder, now or
    // later.
    Q_INVOKABLE bool stream(const QString& method,
                            const QString& path,
                            const QJSValue& handler);

    // `handler(socket)` is called with a JsWebSocket for each client that upgrades on `path` (an
    // exact match, no captures). False if `handler` is not a function.
    Q_INVOKABLE bool ws(const QString& path, const QJSValue& handler);

    // Serves the files under `rootDir` to GET and HEAD for the paths at or below `urlPrefix` that no
    // route takes. The mount added last is asked first. A file outside of rootDir, a link's target
    // too, counts as missing.
    // `fallback` answers a browser that navigates to a path without a file: a file under rootDir,
    // or a function that is called like a route handler.
    Q_INVOKABLE void serveStatic(const QString& rootDir,
                                 const QString& urlPrefix = QStringLiteral("/"),
                                 const QJSValue& fallback = QJSValue());

    // Returns the port, 0 on failure. Port 0 takes any free one. Keeps the process while it listens.
    Q_INVOKABLE quint16 listen(const QString& host = QStringLiteral("0.0.0.0"),
                               int port = 0);

    // The same over TLS, with PEM files. The certificate file may hold a chain, own certificate
    // first. `keyAlgo` is rsa, ec or dsa; `passphrase` is for an encrypted key. A warning names what
    // failed.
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

    // The gate before a WebSocket exists. `fn(req)` gets what a route handler gets, without a body.
    // Only true lets the client in; {status, reason} refuses with that status, anything else, a
    // throw and a Promise too, with 403. A path that ws() does not know is refused without asking.
    Q_INVOKABLE void setWebSocketAuth(const QJSValue& fn);

    Q_INVOKABLE void close();
    Q_INVOKABLE bool isListening() const;
    Q_INVOKABLE quint16 serverPort() const;

private:
    // How a route answers: a whole response, or `res` to write to.
    enum class Kind { Whole, Stream };

    // Checks the arguments of route() and stream() and registers a functor with as many QString
    // parameters as the path has `<arg>`: Qt wants the count at compile time.
    bool addRoute(Kind kind, const QString& method, const QString& path,
                  const QJSValue& handler);
    static constexpr int kMaxCaptures = 8;
    template <std::size_t... I>
    bool routeN(Kind kind, QHttpServerRequest::Method method, const QString& path,
                const QJSValue& handler, std::index_sequence<I...>);

    // Every request comes through here.
    void dispatch(Kind kind, const QJSValue& handler, const QHttpServerRequest& request,
                  QHttpServerResponder&& responder, const QStringList& params);
    void answer(const QJSValue& handler, const QHttpServerRequest& request,
                HttpAnswer&& to, const QStringList& params = {});
    void answerStream(const QJSValue& handler, const QHttpServerRequest& request,
                      HttpAnswer&& to, const QStringList& params);
    void answerUnrouted(const QHttpServerRequest& request, HttpAnswer&& to);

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

    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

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

    KeepAlive m_alive;          // while it listens
};
