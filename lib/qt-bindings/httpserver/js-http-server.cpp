#include "js-http-server.h"
#include "accepted-web-socket.h"
#include "event-tracker.h"
#include "http-answer.h"
#include "http-connection.h"
#include "js-args.h"
#include "web-socket-util.h"

#include <QFile>
#include <QHostAddress>
#include <QHttpServerWebSocketUpgradeResponse>
#include <QQmlEngine>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QUrlQuery>
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
#include <QHttpServerConfiguration>
#endif

#include <algorithm>
#include <chrono>
#include <climits>
#include <memory>
#include <utility>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsHttpServer::s_tracker = nullptr;

// As Qt 6.11.
static constexpr qint64 kDefaultMaxBody = 32 * 1024 * 1024;

// -----------------------------------------------------------------------------

JsHttpServer::JsHttpServer(QObject* parent)
    : QObject(parent), m_server(new QHttpServer(this)),
      m_maximumBodySize(kDefaultMaxBody), m_maximumMessage(kDefaultMaxMessage)
{
    // Requests no route takes. Always ours, not only with static mounts: the body
    // limit has to see every request (HttpConnection::requestArrived).
    m_server->setMissingHandler(this,
        [this](const QHttpServerRequest& request, QHttpServerResponder& responder) {
            HttpAnswer to(request, std::move(responder), arrived(request));
            if (!refuseTooLarge(request, to))
                answerUnrouted(request, std::move(to));
        });
    applyConfiguration();
}

JsHttpServer::~JsHttpServer()
{
    if (m_retained)
        releaseTracker();

    // An unanswered request holds a QHttpServerResponder, and that uses the
    // connection m_server owns: the answers go first.
    qDeleteAll(findChildren<PromiseWatch*>(Qt::FindDirectChildrenOnly));
    qDeleteAll(findChildren<HttpStreamResponder*>(Qt::FindDirectChildrenOnly));
    qDeleteAll(findChildren<HttpConnection*>(Qt::FindDirectChildrenOnly));
    delete m_server;
}

// -----------------------------------------------------------------------------

bool JsHttpServer::typeError(const QString& message)
{
    if (QQmlEngine* engine = engineOf(this))
        engine->throwError(QJSValue::TypeError, QStringLiteral("HttpServer.") + message);
    return false;
}

bool JsHttpServer::route(const QString& method, const QString& path, const QJSValue& h)
{
    return addRoute(Kind::Whole, method, path, h);
}

bool JsHttpServer::stream(const QString& method, const QString& path, const QJSValue& h)
{
    return addRoute(Kind::Stream, method, path, h);
}

bool JsHttpServer::get(const QString& path, const QJSValue& h)     { return route(QStringLiteral("GET"), path, h); }
bool JsHttpServer::post(const QString& path, const QJSValue& h)    { return route(QStringLiteral("POST"), path, h); }
bool JsHttpServer::put(const QString& path, const QJSValue& h)     { return route(QStringLiteral("PUT"), path, h); }
bool JsHttpServer::del(const QString& path, const QJSValue& h)     { return route(QStringLiteral("DELETE"), path, h); }
bool JsHttpServer::patch(const QString& path, const QJSValue& h)   { return route(QStringLiteral("PATCH"), path, h); }
bool JsHttpServer::head(const QString& path, const QJSValue& h)    { return route(QStringLiteral("HEAD"), path, h); }
bool JsHttpServer::options(const QString& path, const QJSValue& h) { return route(QStringLiteral("OPTIONS"), path, h); }

// -----------------------------------------------------------------------------

bool JsHttpServer::addRoute(Kind kind, const QString& method, const QString& path,
                            const QJSValue& handler)
{
    const QString name = kind == Kind::Stream ? QStringLiteral("stream") : QStringLiteral("route");
    if (!handler.isCallable())
        return typeError(name + QStringLiteral(": handler must be a function"));
    bool ok = false;
    const auto m = methodFromString(method, ok);
    if (!ok)
        return typeError(name + QStringLiteral(": unknown method '%1'").arg(method));

    // Captures are QString (V4 has no int type anyway — quirk #11); they reach
    // the JS handler as extra args and `req.params`.
    switch (path.count(u'<')) {
    case 0: return routeN(kind, m, path, handler, std::make_index_sequence<0>{});
    case 1: return routeN(kind, m, path, handler, std::make_index_sequence<1>{});
    case 2: return routeN(kind, m, path, handler, std::make_index_sequence<2>{});
    case 3: return routeN(kind, m, path, handler, std::make_index_sequence<3>{});
    case 4: return routeN(kind, m, path, handler, std::make_index_sequence<4>{});
    case 5: return routeN(kind, m, path, handler, std::make_index_sequence<5>{});
    case 6: return routeN(kind, m, path, handler, std::make_index_sequence<6>{});
    case 7: return routeN(kind, m, path, handler, std::make_index_sequence<7>{});
    case kMaxCaptures:
        return routeN(kind, m, path, handler, std::make_index_sequence<kMaxCaptures>{});
    default: break;
    }
    if (QQmlEngine* engine = engineOf(this))
        engine->throwError(QJSValue::RangeError,
            QStringLiteral("HttpServer.%1: too many path captures (max %2)")
                .arg(name).arg(kMaxCaptures));
    return false;
}

// Maps an index-sequence element to a QString functor param type.
template <std::size_t>
using CaptureParam = QString;

template <std::size_t... I>
bool JsHttpServer::routeN(Kind kind, QHttpServerRequest::Method method, const QString& path,
                          const QJSValue& handler, std::index_sequence<I...>)
{
    // The captured QJSValue holds a strong ref for the route's lifetime.
    auto* rule = m_server->route(path, method,
        [this, kind, handler](CaptureParam<I>... captures, const QHttpServerRequest& request,
                              QHttpServerResponder& responder) {
            dispatch(kind, handler, request, std::move(responder), QStringList{captures...});
        });
    return rule != nullptr;
}

// -----------------------------------------------------------------------------

void JsHttpServer::addConnection(QTcpSocket* socket)
{
    auto* connection = new HttpConnection(socket, m_maximumBodySize, m_keepAlive, this);
    m_connections.insert(connection->key(), connection);
    m_fresh.append(connection);
    connect(connection, &HttpConnection::closed, this, [this, connection] {
        if (m_connections.value(connection->key()) == connection)
            m_connections.remove(connection->key());
        m_fresh.removeOne(connection);
        connection->deleteLater();
    });
}

// The files of the process run out. The connections that wait for nothing but their next
// request go, those that have waited longest first, so that a new client gets its turn
// however many the others hold.
bool JsHttpServer::makeRoom()
{
    QList<HttpConnection*> idle;
    for (HttpConnection* connection : std::as_const(m_connections))
        if (connection->isIdle())
            idle.append(connection);
    const qsizetype count = qMin<qsizetype>(8, idle.size());
    std::partial_sort(idle.begin(), idle.begin() + count, idle.end(),
                      [](const HttpConnection* a, const HttpConnection* b) {
                          return a->patience() < b->patience();
                      });
    for (HttpConnection* connection : std::as_const(idle).first(count))
        connection->drop();
    if (count && !std::exchange(m_toldFull, true))
        qWarning("HttpServer: too many open files (see `ulimit -n`), idle connections are closed");
    return count > 0;
}

HttpConnection* JsHttpServer::arrived(const QHttpServerRequest& request)
{
    HttpConnection* connection = m_connections.value(HttpConnection::keyOf(request));
    if (connection)
        connection->requestArrived();
    return connection;
}

// What the connection let through, as it counts headers and chunk marks too.
bool JsHttpServer::refuseTooLarge(const QHttpServerRequest& request, HttpAnswer& to) const
{
    if (m_maximumBodySize < 0 || request.body().size() <= m_maximumBodySize)
        return false;
    to.send(QHttpServerResponse::StatusCode::PayloadTooLarge);
    return true;
}

void JsHttpServer::setMaximumBodySize(qint64 bytes)
{
    m_maximumBodySize = bytes < 0 ? -1 : bytes;
    applyConfiguration();
}

void JsHttpServer::setKeepAliveTimeout(int seconds)
{
    m_keepAlive = seconds <= 0 ? -1 : int(qMin<qint64>(qint64(seconds) * 1000, INT_MAX));
    applyConfiguration();
}

// Qt's own limits, where it has them, would otherwise stay at their defaults.
void JsHttpServer::applyConfiguration()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    QHttpServerConfiguration config = m_server->configuration();
    config.setKeepAliveTimeout(std::chrono::seconds((m_keepAlive < 0 ? INT_MAX : m_keepAlive) / 1000));
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
    config.setMaximumBodySize(m_maximumBodySize);
#endif
    m_server->setConfiguration(config);
#endif
}

// -----------------------------------------------------------------------------

JsOutcome JsHttpServer::call(const QJSValue& fn, const QJSValueList& args)
{
    if (!m_caller)
        m_caller.emplace(*engineOf(this));      // callers have checked it
    return (*m_caller)(fn, args);
}

static bool isPromise(const QJSValue& value)
{
    return value.isObject() && value.property(QStringLiteral("then")).isCallable();
}

void JsHttpServer::whenSettled(const QJSValue& promise, HttpConnection* connection,
                               std::function<void(const QJSValue&)> fulfilled,
                               std::function<void(const QJSValue&)> rejected)
{
    QQmlEngine* engine = engineOf(this);
    if (m_attach.isUndefined()) {
        // `.then` has to run in JavaScript (quirk #33). The watch may be gone when
        // the promise settles, and then has no methods.
        m_attach = engine->evaluate(QStringLiteral(
            "(function(promise, watch) {"
            "  promise.then(function(v) { if (watch.resolve) watch.resolve(v) },"
            "               function(e) { if (watch.reject) watch.reject(e) })"
            "})"));
    }
    auto* watch = new PromiseWatch(std::move(fulfilled), std::move(rejected), this);
    if (connection)
        connect(connection, &HttpConnection::closed, watch, &QObject::deleteLater);
    QQmlEngine::setObjectOwnership(watch, QQmlEngine::CppOwnership);
    const JsOutcome out = call(m_attach, { promise, engine->newQObject(watch) });
    if (out.threw)
        watch->reject(out.value);
}

// -----------------------------------------------------------------------------

void JsHttpServer::dispatch(Kind kind, const QJSValue& handler, const QHttpServerRequest& request,
                            QHttpServerResponder&& responder, const QStringList& params)
{
    HttpAnswer to(request, std::move(responder), arrived(request));
    if (refuseTooLarge(request, to))
        return;
    if (!engineOf(this))
        to.send(QHttpServerResponse::StatusCode::InternalServerError);
    else if (kind == Kind::Stream)
        answerStream(handler, request, std::move(to), params);
    else
        answer(handler, request, std::move(to), params);
}

void JsHttpServer::answer(const QJSValue& handler, const QHttpServerRequest& request,
                          HttpAnswer&& to, const QStringList& params)
{
    // Never silent (cf. quirk #17).
    const auto failed = [](HttpAnswer& answer, const QString& what) {
        qWarning("HttpServer: route handler threw: %s", qPrintable(what));
        answer.send(QHttpServerResponse::StatusCode::InternalServerError);
    };
    QQmlEngine& engine = *engineOf(this);
    const JsOutcome out = call(handler, handlerArgs(request, params));
    if (out.threw) {
        failed(to, out.describe());
        return;
    }
    if (!isPromise(out.value)) {
        to.send(toResponse(engine, *m_caller, out.value));
        return;
    }
    // The answer keeps the connection open until the promise settles.
    auto held = std::make_shared<HttpAnswer>(std::move(to));
    whenSettled(out.value, held->connection(),
        [this, held, &engine](const QJSValue& value) {
            held->send(toResponse(engine, *m_caller, value));
        },
        [held, failed](const QJSValue& reason) { failed(*held, reason.toString()); });
}

void JsHttpServer::answerStream(const QJSValue& handler, const QHttpServerRequest& request,
                                HttpAnswer&& to, const QStringList& params)
{
    HttpConnection* connection = to.connection();
    QPointer<HttpStreamResponder> res = new HttpStreamResponder(std::move(to), this);
    // Pin C++ ownership so V4 GC can't reap it while timers hold `res`.
    QQmlEngine::setObjectOwnership(res, QQmlEngine::CppOwnership);
    QJSValueList args = handlerArgs(request, params);
    args.insert(1, engineOf(this)->newQObject(res));

    const auto failed = [res](const QString& what) {
        qWarning("HttpServer: stream handler threw: %s", qPrintable(what));
        if (res)
            res->fail();
    };
    const JsOutcome out = call(handler, args);
    if (out.threw)
        failed(out.describe());
    else if (isPromise(out.value))
        whenSettled(out.value, connection, [](const QJSValue&) {},
                    [failed](const QJSValue& reason) { failed(reason.toString()); });
}

void JsHttpServer::answerUnrouted(const QHttpServerRequest& request, HttpAnswer&& to)
{
    using Method = QHttpServerRequest::Method;
    const QString path = request.url().path();
    const StaticMount* app = nullptr;
    for (const StaticMount& mount : std::as_const(m_mounts)) {
        if (!mount.covers(path))
            continue;
        if (mount.serve(path, request, to))
            return;
        if (!app && mount.hasFallback())
            app = &mount;
    }
    const bool navigation = (request.method() == Method::Get || request.method() == Method::Head)
                         && request.value("Accept").contains("text/html");
    if (app && navigation) {
        if (app->fallbackFunction().isCallable() && engineOf(this)) {
            // A copy: the handler may add a mount.
            const QJSValue fallback = app->fallbackFunction();
            answer(fallback, request, std::move(to));
            return;
        }
        if (app->serveFallbackFile(to))
            return;
    }
    to.send(QHttpServerResponse::StatusCode::NotFound);
}

void JsHttpServer::serveStatic(const QString& rootDir, const QString& urlPrefix,
                               const QJSValue& fallback)
{
    m_mounts.prepend(StaticMount(rootDir, urlPrefix, fallback));    // newest first
}

// -----------------------------------------------------------------------------

QJSValueList JsHttpServer::handlerArgs(const QHttpServerRequest& request,
                                       const QStringList& params)
{
    // Handler is called as handler(req, ...captures) — the captures are also on
    // req.params, so both `function(req)` and `function(req, id)` styles work.
    QJSValueList args{requestObject(request, params)};
    for (const QString& p : params)
        args.append(QJSValue(p));
    return args;
}

QJSValue JsHttpServer::requestObject(const QHttpServerRequest& req, const QStringList& params)
{
    QQmlEngine* engine = engineOf(this);
    QJSValue obj = engine->newObject();
    obj.setProperty(QStringLiteral("method"), methodToString(req.method()));
    obj.setProperty(QStringLiteral("path"), req.url().path());
    obj.setProperty(QStringLiteral("url"), req.url().toString());
    // The peer, an IPv4-mapped IPv6 address unwrapped ("::ffff:1.2.3.4" -> "1.2.3.4").
    const QHostAddress peer = req.remoteAddress();
    bool v4 = false;
    const quint32 a4 = peer.toIPv4Address(&v4);
    obj.setProperty(QStringLiteral("remoteAddress"), v4 ? QHostAddress(a4).toString() : peer.toString());

    // captured `<arg>` path segments, positional
    QJSValue paramsArr = engine->newArray(quint32(params.size()));
    for (qsizetype i = 0; i < params.size(); ++i)
        paramsArr.setProperty(quint32(i), params[i]);
    obj.setProperty(QStringLiteral("params"), paramsArr);

    // query string -> { key: value }
    QJSValue query = engine->newObject();
    const QUrlQuery qq(req.url());
    for (const auto& item : qq.queryItems(QUrl::FullyDecoded))
        query.setProperty(item.first, item.second);
    obj.setProperty(QStringLiteral("query"), query);

    // headers -> { name: value }. One that came several times is one list (RFC 9110
    // §5.3), as in JsWebSocket::requestHeaders(): no copy hides another.
    QHash<QByteArray, QByteArray> joined;
    for (const auto& [name, value] : req.headers().toListOfPairs()) {
        const auto known = joined.find(name.toLower());
        if (known == joined.end())
            joined.insert(name.toLower(), value);
        else
            known->append(known.key() == "cookie" ? "; " : ", ").append(value);
    }
    QJSValue headers = engine->newObject();
    for (auto it = joined.cbegin(); it != joined.cend(); ++it)
        headers.setProperty(QString::fromLatin1(it.key()), QString::fromLatin1(it.value()));
    obj.setProperty(QStringLiteral("headers"), headers);

    // body (QByteArray) -> ArrayBuffer
    obj.setProperty(QStringLiteral("body"), engine->toScriptValue(toScript(req.body())));
    return obj;
}

// -----------------------------------------------------------------------------

bool JsHttpServer::ws(const QString& path, const QJSValue& handler)
{
    if (!handler.isCallable())
        return typeError(QStringLiteral("ws: handler must be a function"));
    m_wsHandlers.insert(path, handler);
    installWebSocketDispatch();
    return true;
}

void JsHttpServer::setWebSocketAuth(const QJSValue& fn)
{
    if (!fn.isCallable() && !fn.isUndefined() && !fn.isNull())
        typeError(QStringLiteral("setWebSocketAuth: expects a function"));
    else
        m_wsAuth = fn;
}

void JsHttpServer::installWebSocketDispatch()
{
    if (m_wsInstalled)
        return;
    m_wsInstalled = true;

    using Verdict = QHttpServerWebSocketUpgradeResponse;

    // Accept the upgrade only for a path some ws() call registered; otherwise
    // defer to any other verifier (default = deny). The verifier runs on the
    // main thread, so reading m_wsHandlers is safe.
    const auto verdictOn = [this](const QHttpServerRequest& req) -> Verdict {
        if (!m_wsHandlers.contains(req.url().path()))
            return Verdict::passToNext();
        if (!engineOf(this))
            return Verdict::deny();
        if (m_wsAuth.isCallable()) {
            // The auth gate. Fail CLOSED: only an answer can admit a peer.
            const JsOutcome out = call(m_wsAuth, { requestObject(req, {}) });
            const QJSValue& v = out.value;
            if (out.threw || v.isError() || isPromise(v)) {
                qWarning("HttpServer: WebSocket auth handler %s — refusing",
                         isPromise(v) && !out.threw
                             ? "returned a Promise, but has to answer at once"
                             : qPrintable(QStringLiteral("threw (%1)").arg(out.summary())));
                return Verdict::deny();
            }
            if (v.isObject() && v.hasProperty(QStringLiteral("status"))) {
                const int status = v.property(QStringLiteral("status")).toInt();
                return Verdict::deny(status >= 400 && status < 600 ? status : 403,
                                     v.property(QStringLiteral("reason")).toString().toUtf8());
            }
            if (!v.isBool() || !v.toBool()) {
                if (!v.isBool() && !v.isNull())     // meant as a yes, or forgotten
                    qWarning("HttpServer: WebSocket auth handler returned %s, only true "
                             "accepts — refusing",
                             v.isUndefined() ? "nothing" : "something other than true or false");
                return Verdict::deny();
            }
        }
        return Verdict::accept();
    };
    m_server->addWebSocketUpgradeVerifier(this, [this, verdictOn](const QHttpServerRequest& req) {
        const QPointer<HttpConnection> connection = arrived(req);
        const Verdict verdict = verdictOn(req);
        if (connection && verdict.type() == Verdict::ResponseType::Accept)
            connection->becameWebSocket();
        else if (connection)
            connection->refusedUpgrade();     // Qt sends the refusal
        return verdict;
    });

    connect(m_server, &QHttpServer::newWebSocketConnection,
            this, &JsHttpServer::dispatchWebSocket);
}

void JsHttpServer::dispatchWebSocket()
{
    while (m_server->hasPendingWebSocketConnections()) {
        std::unique_ptr<QWebSocket> sock = m_server->nextPendingWebSocketConnection();
        QQmlEngine* engine = engineOf(this);
        if (!engine || !sock)
            continue;   // socket destructs -> connection closed

        const auto handler = m_wsHandlers.constFind(sock->requestUrl().path());
        if (handler == m_wsHandlers.constEnd())
            continue;   // no handler (raced with a removal) -> drop

        limitMessages(sock.get(), m_maximumMessage);
        HttpConnection* connection = m_connections.value(HttpConnection::keyOf(*sock));
        auto* ws = new JsWebSocket(std::move(sock), connection, m_maximumBacklog, this);
        // Pin C++ ownership so V4 GC can't reap it while the connection lives.
        QQmlEngine::setObjectOwnership(ws, QQmlEngine::CppOwnership);

        const JsOutcome out = call(handler.value(), { engine->newQObject(ws) });
        if (out.threw)
            qWarning("HttpServer: ws handler threw: %s", qPrintable(out.describe()));
    }
}

// -----------------------------------------------------------------------------

quint16 JsHttpServer::startListening(QTcpServer* server, const QString& host, quint16 port)
{
    const QHostAddress addr = host.isEmpty() ? QHostAddress::Any : QHostAddress(host);
    if (!server->listen(addr, port)
        || (!m_server->servers().contains(server) && !m_server->bind(server))) {
        qWarning("HttpServer: failed to listen on %s:%d", qPrintable(host), port);
        server->close();
        return 0;
    }
    // After bind(): this runs when Qt has taken a new connection, and so has its
    // own handler on the socket. Which of the two signals Qt uses is its matter.
    const auto seenByQt = [this] {
        for (HttpConnection* connection : std::exchange(m_fresh, {}))
            connection->connectLast();
    };
    disconnect(server, nullptr, this, nullptr);
    connect(server, &QTcpServer::newConnection, this, seenByQt);
    connect(server, &QTcpServer::pendingConnectionAvailable, this, seenByQt);
    m_tcp = server;
    retainTracker();
    return server->serverPort();
}

// Qt 6.8 has no QHttpServer::listen(); the server listens on a QTcpServer of ours.
quint16 JsHttpServer::listen(const QString& host, int port)
{
    if (isListening())
        return m_tcp->serverPort();
    const auto p = portArg(this, port);
    if (!p)
        return 0;
    if (!m_plain)
        m_plain = new HookedServer<QTcpServer>([this](QTcpSocket* s) { addConnection(s); },
                                               [this] { return makeRoom(); }, this);
    return startListening(m_plain, host, *p);
}

quint16 JsHttpServer::listenTls(const QString& certFile,
                                const QString& keyFile,
                                const QString& host,
                                int port,
                                const QString& keyAlgo,
                                const QString& passphrase)
{
    if (isListening())
        return m_tcp->serverPort();
    const auto p = portArg(this, port);
    if (!p)
        return 0;

    // Load the PEM certificate, with the intermediate ones that may follow it.
    QFile certf(certFile);
    if (!certf.open(QIODevice::ReadOnly)) {
        qWarning("HttpServer: cannot open certificate '%s'", qPrintable(certFile));
        return 0;
    }
    const QList<QSslCertificate> chain = QSslCertificate::fromDevice(&certf, QSsl::Pem);
    if (chain.isEmpty()) {
        qWarning("HttpServer: invalid PEM certificate '%s'", qPrintable(certFile));
        return 0;
    }

    // Load the PEM private key (algorithm-selected).
    QSsl::KeyAlgorithm algo = QSsl::Rsa;
    const QString a = keyAlgo.trimmed().toLower();
    if (a == QStringLiteral("ec"))       algo = QSsl::Ec;
    else if (a == QStringLiteral("dsa")) algo = QSsl::Dsa;

    QFile keyf(keyFile);
    if (!keyf.open(QIODevice::ReadOnly)) {
        qWarning("HttpServer: cannot open private key '%s'", qPrintable(keyFile));
        return 0;
    }
    const QSslKey key(&keyf, algo, QSsl::Pem, QSsl::PrivateKey, passphrase.toUtf8());
    if (key.isNull()) {
        qWarning("HttpServer: invalid PEM private key '%s'", qPrintable(keyFile));
        return 0;
    }

    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setLocalCertificateChain(chain);
    cfg.setPrivateKey(key);

    // QSslServer IS a QTcpServer; the TLS handshake is transparent to QHttpServer.
    using TlsServer = HookedServer<QSslServer>;
    if (!m_tls)
        m_tls = new TlsServer([this](QTcpSocket* s) { addConnection(s); },
                              [this] { return makeRoom(); }, this);
    static_cast<TlsServer*>(m_tls)->setSslConfiguration(cfg);
    return startListening(m_tls, host, *p);
}

void JsHttpServer::close()
{
    if (m_tcp)
        m_tcp->close();
    if (m_retained)
        releaseTracker();
}

bool JsHttpServer::isListening() const
{
    return m_tcp && m_tcp->isListening();
}

quint16 JsHttpServer::serverPort() const
{
    return m_tcp ? m_tcp->serverPort() : quint16(0);
}

// -----------------------------------------------------------------------------

QHttpServerRequest::Method JsHttpServer::methodFromString(const QString& method, bool& ok)
{
    ok = true;
    const QString s = method.trimmed().toUpper();
    if (s == QStringLiteral("GET"))     return QHttpServerRequest::Method::Get;
    if (s == QStringLiteral("POST"))    return QHttpServerRequest::Method::Post;
    if (s == QStringLiteral("PUT"))     return QHttpServerRequest::Method::Put;
    if (s == QStringLiteral("DELETE"))  return QHttpServerRequest::Method::Delete;
    if (s == QStringLiteral("PATCH"))   return QHttpServerRequest::Method::Patch;
    if (s == QStringLiteral("HEAD"))    return QHttpServerRequest::Method::Head;
    if (s == QStringLiteral("OPTIONS")) return QHttpServerRequest::Method::Options;
    if (s == QStringLiteral("ANY"))     return QHttpServerRequest::Method::AnyKnown;
    ok = false;
    return QHttpServerRequest::Method::Unknown;
}

QString JsHttpServer::methodToString(QHttpServerRequest::Method m)
{
    switch (m) {
    case QHttpServerRequest::Method::Get:     return QStringLiteral("GET");
    case QHttpServerRequest::Method::Post:    return QStringLiteral("POST");
    case QHttpServerRequest::Method::Put:     return QStringLiteral("PUT");
    case QHttpServerRequest::Method::Delete:  return QStringLiteral("DELETE");
    case QHttpServerRequest::Method::Patch:   return QStringLiteral("PATCH");
    case QHttpServerRequest::Method::Head:    return QStringLiteral("HEAD");
    case QHttpServerRequest::Method::Options: return QStringLiteral("OPTIONS");
    case QHttpServerRequest::Method::Connect: return QStringLiteral("CONNECT");
    case QHttpServerRequest::Method::Trace:   return QStringLiteral("TRACE");
    default: return QStringLiteral("UNKNOWN");
    }
}

// -----------------------------------------------------------------------------

void JsHttpServer::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsHttpServer::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
