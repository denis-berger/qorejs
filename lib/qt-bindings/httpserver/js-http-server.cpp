#include "js-http-server.h"
#include "event-tracker.h"
#include "web-socket-device.h"

#include <QDateTime>
#include <QDir>
#include <QPointer>
#include <QFileInfo>
#include <QHostAddress>
#include <QHttpHeaders>
#include <QHttpServerResponder>
#include <QHttpServerWebSocketUpgradeResponse>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJSValueIterator>
#include <QMimeDatabase>
#include <QNetworkRequest>
#include <QPromise>
#include <QQmlEngine>
#include <QUrlQuery>
#include <QWebSocket>

#include <QFile>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>

#include <memory>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsHttpServer::s_tracker = nullptr;
thread_local QQmlEngine*   JsHttpServer::s_engine  = nullptr;

// -----------------------------------------------------------------------------

JsHttpServer::JsHttpServer(QObject* parent)
    : QObject(parent), m_server(new QHttpServer(this)) {}

// -----------------------------------------------------------------------------

bool JsHttpServer::route(const QString& method,
                         const QString& pathPattern,
                         const QJSValue& handler)
{
    if (!handler.isCallable()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.route: handler must be a function"));
        return false;
    }
    bool ok = false;
    const auto m = methodFromString(method, ok);
    if (!ok) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.route: unknown method '%1'").arg(method));
        return false;
    }
    return addRoute(m, pathPattern, handler);
}

bool JsHttpServer::get(const QString& path, const QJSValue& h)     { return route(QStringLiteral("GET"), path, h); }
bool JsHttpServer::post(const QString& path, const QJSValue& h)    { return route(QStringLiteral("POST"), path, h); }
bool JsHttpServer::put(const QString& path, const QJSValue& h)     { return route(QStringLiteral("PUT"), path, h); }
bool JsHttpServer::del(const QString& path, const QJSValue& h)     { return route(QStringLiteral("DELETE"), path, h); }
bool JsHttpServer::patch(const QString& path, const QJSValue& h)   { return route(QStringLiteral("PATCH"), path, h); }
bool JsHttpServer::head(const QString& path, const QJSValue& h)    { return route(QStringLiteral("HEAD"), path, h); }
bool JsHttpServer::options(const QString& path, const QJSValue& h) { return route(QStringLiteral("OPTIONS"), path, h); }

// -----------------------------------------------------------------------------

bool JsHttpServer::addRoute(QHttpServerRequest::Method method,
                            const QString& pathPattern,
                            const QJSValue& handler)
{
    // Count `<arg>` placeholders and register a functor of matching arity: Qt
    // binds each placeholder to a leading functor param, and the arity is fixed
    // at compile time, so a per-count switch is the bridge to a runtime pattern.
    // Captures are QString (V4 has no int type anyway — quirk #11); they reach
    // the JS handler as extra args and `req.params`.
    const int n = int(pathPattern.count(u'<'));
    if (n > kMaxCaptures) {
        if (s_engine)
            s_engine->throwError(QJSValue::RangeError,
                QStringLiteral("HttpServer.route: too many path captures (max %1)")
                    .arg(kMaxCaptures));
        return false;
    }

    switch (n) {
    case 0: return routeN(method, pathPattern, handler, std::make_index_sequence<0>{});
    case 1: return routeN(method, pathPattern, handler, std::make_index_sequence<1>{});
    case 2: return routeN(method, pathPattern, handler, std::make_index_sequence<2>{});
    case 3: return routeN(method, pathPattern, handler, std::make_index_sequence<3>{});
    case 4: return routeN(method, pathPattern, handler, std::make_index_sequence<4>{});
    case 5: return routeN(method, pathPattern, handler, std::make_index_sequence<5>{});
    case 6: return routeN(method, pathPattern, handler, std::make_index_sequence<6>{});
    case 7: return routeN(method, pathPattern, handler, std::make_index_sequence<7>{});
    default: return routeN(method, pathPattern, handler, std::make_index_sequence<8>{});
    }
}

// Maps an index-sequence element to a QString functor param type.
template <std::size_t>
using CaptureParam = QString;

template <std::size_t... I>
bool JsHttpServer::routeN(QHttpServerRequest::Method method,
                          const QString& pathPattern,
                          const QJSValue& handler,
                          std::index_sequence<I...>)
{
    // The captured QJSValue holds a strong ref for the route's lifetime. The
    // functor always returns QFuture<QHttpServerResponse> so one route type
    // covers both sync (ready future) and async (pending future) handlers.
    auto* rule = m_server->route(pathPattern, method,
        [this, handler](CaptureParam<I>... caps, const QHttpServerRequest& req)
                -> QFuture<QHttpServerResponse> {
            return dispatch(handler, req, QStringList{caps...});
        });
    return rule != nullptr;
}

// -----------------------------------------------------------------------------

namespace {

// Wraps a ready value in an already-finished future (the sync-handler path).
QFuture<QHttpServerResponse> readyFuture(QHttpServerResponse&& resp)
{
    QPromise<QHttpServerResponse> p;
    p.start();
    p.addResult(std::move(resp));
    p.finish();
    return p.future();
}

} // namespace

// One per pending async request. Holds the QPromise whose future the route
// returned; the JS handler's Promise settles it (from inside an evaluate, so the
// .then reaction actually fires — quirk #33). Mirrors DbusSignalRelay
// (lib/qt-bindings/dbus/js-dbus-interface.cpp): a QObject holding a QJSValue-
// reachable callback surface, invoked from an external event.
class HttpAsyncResolver : public QObject {
    Q_OBJECT
public:
    HttpAsyncResolver(JsHttpServer* server, QObject* parent)
        : QObject(parent), m_server(server)
    {
        m_promise.start();   // future() is pending until resolve/reject
    }

    QFuture<QHttpServerResponse> future() { return m_promise.future(); }

    // JS handler's Promise fulfilled -> convert the value like a sync return.
    Q_INVOKABLE void resolve(const QJSValue& value)
    {
        m_promise.addResult(m_server->buildResponse(value));
        m_promise.finish();
        deleteLater();
    }

    // JS handler's Promise rejected -> 500, never silent (cf. quirk #17).
    Q_INVOKABLE void reject(const QJSValue& err)
    {
        qWarning("HttpServer: async route handler rejected: %s",
                 qPrintable(err.toString()));
        m_promise.addResult(
            QHttpServerResponse(QHttpServerResponse::StatusCode::InternalServerError));
        m_promise.finish();
        deleteLater();
    }

private:
    JsHttpServer* m_server;
    QPromise<QHttpServerResponse> m_promise;
};

// -----------------------------------------------------------------------------

// JS-facing wrapper over a moved QHttpServerResponder for chunked streaming. The
// responder is move-only and holds the connection; keeping it alive here lets
// the JS handler write chunks across event-loop turns, then end() flushes the
// terminating chunk and self-destructs.
class HttpStreamResponder : public QObject {
    Q_OBJECT
public:
    HttpStreamResponder(QHttpServerResponder&& responder, QObject* parent)
        : QObject(parent), m_responder(std::move(responder)) {}

    // Begins the chunked response. `typeOrHeaders`: a string mime type, or an
    // object of header name->value; omitted -> text/plain. Idempotent.
    Q_INVOKABLE void writeHead(int status, const QJSValue& typeOrHeaders = QJSValue())
    {
        if (m_begun || m_ended)
            return;
        const auto sc = QHttpServerResponder::StatusCode(status > 0 ? status : 200);
        if (typeOrHeaders.isObject() && !typeOrHeaders.isNull()) {
            QHttpHeaders h;
            QJSValueIterator it(typeOrHeaders);
            while (it.hasNext()) {
                it.next();
                h.append(it.name().toUtf8(), it.value().toString().toUtf8());
            }
            m_responder.writeBeginChunked(h, sc);
        } else {
            QByteArray mime = "text/plain";
            if (typeOrHeaders.isString())
                mime = typeOrHeaders.toString().toUtf8();
            m_responder.writeBeginChunked(mime, sc);
        }
        m_begun = true;
    }

    Q_INVOKABLE void write(const QJSValue& chunk)
    {
        if (m_ended)
            return;
        if (!m_begun)
            writeHead(200);
        m_responder.writeChunk(toBytes(chunk));
    }

    Q_INVOKABLE void end(const QJSValue& chunk = QJSValue())
    {
        if (m_ended)
            return;
        if (!m_begun)
            writeHead(200);
        m_responder.writeEndChunked(chunk.isUndefined() || chunk.isNull()
                                        ? QByteArray() : toBytes(chunk));
        m_ended = true;
        deleteLater();
    }

    // Non-chunked error path for a handler that threw before writing anything.
    void sendError(int status)
    {
        if (m_begun || m_ended)
            return;
        m_responder.write(QHttpServerResponder::StatusCode(status));
        m_ended = true;
        deleteLater();
    }

private:
    static QByteArray toBytes(const QJSValue& v)
    {
        if (v.isString())
            return v.toString().toUtf8();
        const QVariant var = v.toVariant();
        if (var.metaType().id() == QMetaType::QByteArray)
            return var.toByteArray();
        return v.toString().toUtf8();
    }

    QHttpServerResponder m_responder;
    bool m_begun = false;
    bool m_ended = false;
};

// -----------------------------------------------------------------------------

// JS-facing wrapper over an accepted QWebSocket. Owns the socket (parented to
// this), re-exposes send()/close() as Q_INVOKABLE (quirk #16: raw public methods
// on a returned QObject* are invisible), and forwards the socket's signals as
// message/binaryMessage/closed for JS `.connect`. Binary payloads convert
// QByteArray -> ArrayBuffer via the standard binding rule. Self-destructs on
// disconnect.
class JsWebSocket : public QObject {
    Q_OBJECT
public:
    JsWebSocket(std::unique_ptr<QWebSocket> sock, QObject* parent)
        : QObject(parent), m_sock(sock.release())
    {
        m_sock->setParent(this);
        connect(m_sock, &QWebSocket::textMessageReceived,
                this, &JsWebSocket::message);
        connect(m_sock, &QWebSocket::binaryMessageReceived,
                this, &JsWebSocket::binaryMessage);
        connect(m_sock, &QWebSocket::pong, this,
                [this](quint64 elapsed, const QByteArray&) { emit pong(double(elapsed)); });
        connect(m_sock, &QWebSocket::disconnected, this, [this] {
            emit closed(int(m_sock->closeCode()), m_sock->closeReason());
            deleteLater();
        });
    }

    // Sends text for a string, binary for an ArrayBuffer/QByteArray.
    Q_INVOKABLE void send(const QJSValue& msg)
    {
        if (msg.isString()) {
            m_sock->sendTextMessage(msg.toString());
            return;
        }
        const QVariant v = msg.toVariant();
        if (v.metaType().id() == QMetaType::QByteArray)
            m_sock->sendBinaryMessage(v.toByteArray());
        else
            m_sock->sendTextMessage(msg.toString());
    }

    // Sends a ping frame; the peer's reply arrives as the `pong` signal (round-
    // trip ms). Optional payload echoed back by the peer.
    Q_INVOKABLE void ping(const QJSValue& payload = QJSValue())
    {
        m_sock->ping(payload.isString() ? payload.toString().toUtf8() : QByteArray());
    }

    // Closes with an optional WebSocket close code (default 1000 normal) + reason.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString())
    {
        m_sock->close(QWebSocketProtocol::CloseCode(code), reason);
    }

    // The byte-stream door onto this socket, for a consumer that wants a
    // QIODevice — a Tui `Screen`'s `ttyDevice`, i.e. StreamTty. BINARY messages
    // only; text stays on `message` as the control channel. Created once,
    // parented here (CppOwnership); StreamTty reparents it and the device
    // tolerates outliving this wrapper (see web-socket-device.h).
    Q_INVOKABLE QObject* device()
    {
        if (!m_device)
            m_device = new WebSocketDevice(m_sock, this);
        return m_device;
    }

    Q_INVOKABLE QString path() const { return m_sock->requestUrl().path(); }
    Q_INVOKABLE QString url() const { return m_sock->requestUrl().toString(); }
    Q_INVOKABLE QString peerAddress() const { return m_sock->peerAddress().toString(); }

    // The upgrade request's headers, as the `setWebSocketAuth` hook saw them
    // ({Name: value}, names as sent). This is what ties the upgrade's verdict to
    // the connection: the hook and the `ws()` handler run at different times with
    // nothing in common but the socket, so a handler that needs to know WHO the
    // hook admitted (a browser's session cookie — plans/020-wui.md §9.9a gap 2) reads
    // the same credential again here. Qt copies the handshake's headers into the
    // accepted socket's request(), so nothing has to be stashed between the two.
    Q_INVOKABLE QVariantMap requestHeaders() const
    {
        QVariantMap out;
        const QNetworkRequest req = m_sock->request();
        for (const QByteArray& name : req.rawHeaderList())
            out.insert(QString::fromLatin1(name), QString::fromLatin1(req.rawHeader(name)));
        return out;
    }

signals:
    void message(const QString& text);
    void binaryMessage(const QByteArray& data);
    void pong(double elapsedMs);
    void closed(int code, const QString& reason);

private:
    QWebSocket*             m_sock;
    QPointer<WebSocketDevice> m_device;   // lazily created; may be reparented away
};

// -----------------------------------------------------------------------------

JsHttpServer::~JsHttpServer()
{
    if (m_retained)
        releaseTracker();

    // An unanswered request holds a QHttpServerResponder, and that uses the
    // connection m_server owns: the answers go first. (A pending resolver holds
    // the one of a serveStatic() fallback, through its future's continuation.)
    qDeleteAll(findChildren<HttpAsyncResolver*>(Qt::FindDirectChildrenOnly));
    qDeleteAll(findChildren<HttpStreamResponder*>(Qt::FindDirectChildrenOnly));
    delete m_server;
}

// -----------------------------------------------------------------------------

bool JsHttpServer::ws(const QString& path, const QJSValue& handler)
{
    if (!handler.isCallable()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.ws: handler must be a function"));
        return false;
    }
    m_wsHandlers.insert(path, handler);
    installWebSocketDispatch();
    return true;
}

void JsHttpServer::setWebSocketAuth(const QJSValue& fn)
{
    if (!fn.isCallable() && !fn.isUndefined() && !fn.isNull()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.setWebSocketAuth: expects a function"));
        return;
    }
    m_wsAuth = fn;
}

void JsHttpServer::installWebSocketDispatch()
{
    if (m_wsInstalled)
        return;
    m_wsInstalled = true;

    using UpgradeResponse = QHttpServerWebSocketUpgradeResponse;

    // Accept the upgrade only for a path some ws() call registered; otherwise
    // defer to any other verifier (default = deny). The verifier runs on the
    // main thread, so reading m_wsHandlers is safe.
    m_server->addWebSocketUpgradeVerifier(this,
        [this](const QHttpServerRequest& req) -> UpgradeResponse {
            if (!m_wsHandlers.contains(req.url().path()))
                return UpgradeResponse::passToNext();
            if (!m_wsAuth.isCallable())
                return UpgradeResponse::accept();

            // The auth gate. Fail CLOSED: a throwing handler refuses.
            QJSValue verdict = m_wsAuth.call({buildRequestObject(req, {})});
            if (verdict.isError()) {
                qWarning("HttpServer: WebSocket auth handler threw (%s) — refusing",
                         qPrintable(verdict.property(QStringLiteral("message")).toString()));
                return UpgradeResponse::deny();
            }
            if (verdict.isBool() && !verdict.toBool())
                return UpgradeResponse::deny();
            if (verdict.isObject() && verdict.hasProperty(QStringLiteral("status"))) {
                const int status = verdict.property(QStringLiteral("status")).toInt();
                const QByteArray reason =
                    verdict.property(QStringLiteral("reason")).toString().toUtf8();
                return UpgradeResponse::deny(status, reason);
            }
            if (verdict.isNull() || verdict.isUndefined())
                return verdict.isNull() ? UpgradeResponse::deny()
                                        : UpgradeResponse::accept();
            return UpgradeResponse::accept();
        });

    connect(m_server, &QHttpServer::newWebSocketConnection,
            this, &JsHttpServer::dispatchWebSocket);
}

void JsHttpServer::dispatchWebSocket()
{
    while (m_server->hasPendingWebSocketConnections()) {
        std::unique_ptr<QWebSocket> sock = m_server->nextPendingWebSocketConnection();
        if (!s_engine || !sock)
            continue;   // socket destructs -> connection closed

        const QString path = sock->requestUrl().path();
        auto it = m_wsHandlers.constFind(path);
        if (it == m_wsHandlers.constEnd())
            continue;   // no handler (raced with a removal) -> drop

        auto* ws = new JsWebSocket(std::move(sock), this);
        QJSValue wsJs = s_engine->newQObject(ws);
        // Pin C++ ownership so V4 GC can't reap it while the connection lives.
        QQmlEngine::setObjectOwnership(ws, QQmlEngine::CppOwnership);

        const QJSValue result = it.value().call(QJSValueList{wsJs});
        if (result.isError())
            qWarning("HttpServer: ws handler threw: %s", qPrintable(result.toString()));
    }
}

// -----------------------------------------------------------------------------

bool JsHttpServer::stream(const QString& method,
                          const QString& path,
                          const QJSValue& handler)
{
    if (!handler.isCallable()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.stream: handler must be a function"));
        return false;
    }
    bool ok = false;
    const auto m = methodFromString(method, ok);
    if (!ok) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("HttpServer.stream: unknown method '%1'").arg(method));
        return false;
    }
    return addStreamRoute(m, path, handler);
}

bool JsHttpServer::addStreamRoute(QHttpServerRequest::Method method,
                                  const QString& path,
                                  const QJSValue& handler)
{
    // Same `<arg>` arity switch as addRoute(): each placeholder binds to a
    // leading QString functor param, so dispatch per compile-time count.
    const int n = int(path.count(u'<'));
    if (n > kMaxCaptures) {
        if (s_engine)
            s_engine->throwError(QJSValue::RangeError,
                QStringLiteral("HttpServer.stream: too many path captures (max %1)")
                    .arg(kMaxCaptures));
        return false;
    }

    switch (n) {
    case 0: return streamRouteN(method, path, handler, std::make_index_sequence<0>{});
    case 1: return streamRouteN(method, path, handler, std::make_index_sequence<1>{});
    case 2: return streamRouteN(method, path, handler, std::make_index_sequence<2>{});
    case 3: return streamRouteN(method, path, handler, std::make_index_sequence<3>{});
    case 4: return streamRouteN(method, path, handler, std::make_index_sequence<4>{});
    case 5: return streamRouteN(method, path, handler, std::make_index_sequence<5>{});
    case 6: return streamRouteN(method, path, handler, std::make_index_sequence<6>{});
    case 7: return streamRouteN(method, path, handler, std::make_index_sequence<7>{});
    default: return streamRouteN(method, path, handler, std::make_index_sequence<8>{});
    }
}

template <std::size_t... I>
bool JsHttpServer::streamRouteN(QHttpServerRequest::Method method,
                                const QString& path,
                                const QJSValue& handler,
                                std::index_sequence<I...>)
{
    // Responder-based route: void functor, Qt injects the leading `<arg>`
    // captures + a QHttpServerResponder we move into a keep-alive wrapper so
    // the handler can stream over time. Captures flow to the handler as extra
    // args after `res` and onto `req.params`.
    auto* rule = m_server->route(path, method,
        [this, handler](CaptureParam<I>... caps,
                        const QHttpServerRequest& req,
                        QHttpServerResponder& responder) {
            if (!s_engine)
                return;   // responder destructs -> connection closed
            auto* res = new HttpStreamResponder(std::move(responder), this);
            QJSValue resJs = s_engine->newQObject(res);
            // Pin C++ ownership so V4 GC can't reap it while timers hold `res`.
            QQmlEngine::setObjectOwnership(res, QQmlEngine::CppOwnership);

            const QStringList params{caps...};
            QJSValueList args{buildRequestObject(req, params), resJs};
            for (const QString& p : params)
                args.append(s_engine->toScriptValue(p));

            const QJSValue result = handler.call(args);
            if (result.isError()) {
                qWarning("HttpServer: stream handler threw: %s",
                         qPrintable(result.toString()));
                res->sendError(int(QHttpServerResponder::StatusCode::InternalServerError));
            }
        });
    return rule != nullptr;
}

// -----------------------------------------------------------------------------

QFuture<QHttpServerResponse> JsHttpServer::dispatch(const QJSValue& handler,
                                                    const QHttpServerRequest& req,
                                                    const QStringList& params)
{
    using SC = QHttpServerResponse::StatusCode;
    if (!s_engine || !handler.isCallable())
        return readyFuture(QHttpServerResponse(SC::InternalServerError));

    // Handler is called as handler(req, ...captures) — the captures are also on
    // req.params, so both `function(req)` and `function(req, id)` styles work.
    QJSValueList args{buildRequestObject(req, params)};
    for (const QString& p : params)
        args.append(s_engine->toScriptValue(p));
    const QJSValue result = handler.call(args);
    if (result.isError()) {
        // JS handler threw synchronously — surface as 500, never silent (#17).
        qWarning("HttpServer: route handler threw: %s", qPrintable(result.toString()));
        return readyFuture(QHttpServerResponse(SC::InternalServerError));
    }

    // Async handler: a thenable return keeps the connection open until it
    // settles. Attach .then INSIDE an evaluate — a post-evaluate C++ .then call
    // never fires (quirk #33) — routing the promise + resolver through uniquely
    // named temp globals (per-request counter, collision-safe under concurrency).
    if (result.property(QStringLiteral("then")).isCallable()) {
        auto* resolver = new HttpAsyncResolver(this, this);
        QFuture<QHttpServerResponse> fut = resolver->future();

        QJSValue resolverJs = s_engine->newQObject(resolver);
        // Pin C++ ownership so V4 GC can't reap the resolver before it settles.
        QQmlEngine::setObjectOwnership(resolver, QQmlEngine::CppOwnership);

        const quint64 n = m_reqSeq++;
        const QString pKey = QStringLiteral("__http_p_%1").arg(n);
        const QString rKey = QStringLiteral("__http_r_%1").arg(n);
        s_engine->globalObject().setProperty(pKey, result);
        s_engine->globalObject().setProperty(rKey, resolverJs);

        s_engine->evaluate(QStringLiteral(
            "(function(p, r){"
            "  p.then(function(v){ r.resolve(v); },"
            "         function(e){ r.reject(e); });"
            "}).call(null, this.%1, this.%2);"
            "delete this.%1; delete this.%2;").arg(pKey, rKey));
        return fut;
    }

    // Synchronous value: convert now, respond immediately.
    return readyFuture(buildResponse(result));
}

// -----------------------------------------------------------------------------

QJSValue JsHttpServer::buildRequestObject(const QHttpServerRequest& req,
                                          const QStringList& params)
{
    QJSValue obj = s_engine->newObject();
    obj.setProperty(QStringLiteral("method"), methodToString(req.method()));
    obj.setProperty(QStringLiteral("path"), req.url().path());
    obj.setProperty(QStringLiteral("url"), req.url().toString());
    // The peer, an IPv4-mapped IPv6 address unwrapped ("::ffff:1.2.3.4" -> "1.2.3.4").
    const QHostAddress peer = req.remoteAddress();
    bool v4 = false;
    const quint32 a4 = peer.toIPv4Address(&v4);
    obj.setProperty(QStringLiteral("remoteAddress"), v4 ? QHostAddress(a4).toString() : peer.toString());

    // captured `<arg>` path segments, positional
    QJSValue paramsArr = s_engine->newArray(quint32(params.size()));
    for (qsizetype i = 0; i < params.size(); ++i)
        paramsArr.setProperty(quint32(i), s_engine->toScriptValue(params[i]));
    obj.setProperty(QStringLiteral("params"), paramsArr);

    // query string -> { key: value }
    QJSValue query = s_engine->newObject();
    const QUrlQuery qq(req.url());
    for (const auto& item : qq.queryItems(QUrl::FullyDecoded))
        query.setProperty(item.first, item.second);
    obj.setProperty(QStringLiteral("query"), query);

    // headers -> { Name: value }
    QJSValue headers = s_engine->newObject();
    for (const auto& p : req.headers().toListOfPairs())
        headers.setProperty(QString::fromLatin1(p.first), QString::fromLatin1(p.second));
    obj.setProperty(QStringLiteral("headers"), headers);

    // body (QByteArray) -> ArrayBuffer
    obj.setProperty(QStringLiteral("body"), s_engine->toScriptValue(req.body()));
    return obj;
}

// -----------------------------------------------------------------------------

QHttpServerResponse JsHttpServer::buildResponse(const QJSValue& result)
{
    using SC = QHttpServerResponse::StatusCode;

    if (result.isUndefined() || result.isNull())
        return QHttpServerResponse(SC::NoContent);

    if (result.isString())
        return QHttpServerResponse(result.toString().toUtf8(), SC::Ok);

    if (result.isObject()) {
        // An ArrayBuffer round-trips through toVariant() as a QByteArray.
        const QVariant v = result.toVariant();
        if (v.metaType().id() == QMetaType::QByteArray)
            return QHttpServerResponse(QByteArray("application/octet-stream"),
                                       v.toByteArray(), SC::Ok);

        // Response descriptor {status, body, headers, type}? Detected by the
        // presence of any reserved key; a plain object without one is JSON.
        const auto has = [&result](const char* k) {
            return result.property(QString::fromLatin1(k)).isUndefined() == false;
        };
        const bool isDescriptor = has("status") || has("body")
                               || has("headers") || has("type");
        if (isDescriptor) {
            int status = result.property(QStringLiteral("status")).toInt();
            if (status <= 0)
                status = 200;

            QByteArray body;
            const QJSValue bodyV = result.property(QStringLiteral("body"));
            if (bodyV.isString())
                body = bodyV.toString().toUtf8();
            else if (!bodyV.isUndefined() && !bodyV.isNull())
                body = bodyV.toVariant().toByteArray();

            QByteArray mime = "text/plain";
            const QJSValue typeV = result.property(QStringLiteral("type"));
            if (typeV.isString())
                mime = typeV.toString().toUtf8();

            QHttpServerResponse resp(mime, body, SC(status));

            // ADD to the headers the constructor set — setHeaders() replaces the
            // whole set, which silently dropped the Content-Type `type` asked
            // for whenever `headers` was present too. A Content-Type named here
            // still wins over `type`.
            const QJSValue hdrs = result.property(QStringLiteral("headers"));
            if (hdrs.isObject()) {
                QHttpHeaders h = resp.headers();
                QJSValueIterator it(hdrs);
                while (it.hasNext()) {
                    it.next();
                    const QByteArray name = it.name().toUtf8();
                    if (name.compare("content-type", Qt::CaseInsensitive) == 0)
                        h.removeAll(QHttpHeaders::WellKnownHeader::ContentType);
                    h.append(name, it.value().toString().toUtf8());
                }
                resp.setHeaders(std::move(h));
            }
            return resp;
        }

        // Plain object -> application/json.
        const QJsonObject json = QJsonDocument::fromVariant(v).object();
        return QHttpServerResponse(json, SC::Ok);
    }

    // number / boolean -> text
    return QHttpServerResponse(result.toString().toUtf8(), SC::Ok);
}

// -----------------------------------------------------------------------------

// Does an Accept-Encoding header admit gzip? A token list with optional
// q-values; "gzip;q=0" (and "*;q=0" without gzip) refuses it.
static bool acceptsGzip(const QByteArray& header)
{
    bool star = false;
    for (const QByteArray& part : header.split(',')) {
        const QList<QByteArray> kv = part.split(';');
        const QByteArray coding = kv.first().trimmed().toLower();
        bool zero = false;
        for (qsizetype i = 1; i < kv.size(); ++i) {
            const QByteArray p = kv[i].trimmed().toLower();
            if (p.startsWith("q=") && p.mid(2).toDouble() <= 0.0)
                zero = true;
        }
        if (coding == "gzip")
            return !zero;
        if (coding == "*")
            star = !zero;
    }
    return star;
}

void JsHttpServer::serveStatic(const QString& rootDir, const QString& urlPrefix,
                               const QJSValue& fallbackArg)
{
    const bool fn = fallbackArg.isCallable();
    const QString fallback = (fn || fallbackArg.isUndefined() || fallbackArg.isNull())
                                 ? QString() : fallbackArg.toString();
    const QString root = QFileInfo(rootDir).absoluteFilePath();
    QString prefix = urlPrefix.isEmpty() ? QStringLiteral("/") : urlPrefix;
    if (!prefix.startsWith(u'/'))
        prefix.prepend(u'/');
    m_staticMounts.prepend({prefix, root, fallback, fn ? fallbackArg : QJSValue()});   // newest first
    installMissingHandler();
}

void JsHttpServer::installMissingHandler()
{
    if (m_missingHandlerInstalled)
        return;
    m_missingHandlerInstalled = true;

    // Fires only for paths no explicit route matched. Serves the first mount
    // whose prefix the path is under; otherwise 404 (the default behavior).
    m_server->setMissingHandler(this,
        [this](const QHttpServerRequest& req, QHttpServerResponder& responder) {
            using SC = QHttpServerResponse::StatusCode;
            const QString path = req.url().path();
            const StaticMount* spa = nullptr;

            for (const auto& mount : std::as_const(m_staticMounts)) {
                const QString& prefix = mount.prefix;
                const QString& root   = mount.root;
                if (!path.startsWith(prefix))
                    continue;
                if (!spa && (!mount.fallback.isEmpty() || mount.fallbackFn.isCallable()))
                    spa = &mount;

                QString rel = path.mid(prefix.size());
                while (rel.startsWith(u'/'))
                    rel.remove(0, 1);
                QString full = QDir(root).filePath(rel);

                QFileInfo fi(full);
                if (fi.isDir()) {
                    fi.setFile(QDir(full).filePath(QStringLiteral("index.html")));
                    full = fi.filePath();
                }
                // A precompressed sibling (<file>.gz) goes out as
                // Content-Encoding: gzip to a client that accepts it — also
                // when the plain file is absent (a gz-only deploy saves flash;
                // every browser sends Accept-Encoding: gzip). A sibling OLDER
                // than its plain file is stale (the file was replaced, the .gz
                // left behind) and is ignored.
                const QFileInfo gz(fi.filePath() + QStringLiteral(".gz"));
                const bool gzFresh = gz.isFile()
                    && (!fi.isFile() || gz.lastModified() >= fi.lastModified());
                const bool useGz = gzFresh && acceptsGzip(req.value("Accept-Encoding"));
                if (!useGz && (!fi.exists() || !fi.isFile()))
                    continue;
                const QFileInfo& sent = useGz ? gz : fi;

                // Traversal guard: the canonical target must live under root.
                const QString canon = sent.canonicalFilePath();
                if (canon.isEmpty()
                    || !(canon == root || canon.startsWith(root + u'/'))) {
                    responder.sendResponse(QHttpServerResponse(SC::Forbidden));
                    return;
                }

                // Conditional requests: without a validator a reload refetches
                // every asset whole (the WUI shell page is no-store by design;
                // its JS/CSS must not be). The ETag is mtime+size — an edit
                // changes it, so a stale cache is never served. The gzip
                // representation gets its own (-gz): a different body.
                const QDateTime mtime = sent.lastModified().toUTC();
                const QString etagStr = QStringLiteral("\"%1-%2%3\"")
                                            .arg(mtime.toSecsSinceEpoch())
                                            .arg(sent.size())
                                            .arg(useGz ? QStringLiteral("-gz") : QString());
                const QByteArray etag = etagStr.toLatin1();
                // Caches must key on Accept-Encoding wherever both can go out.
                const bool varies = gzFresh;
                if (req.value("If-None-Match").contains(etag)) {
                    QHttpServerResponse notModified(QByteArray(), SC::NotModified);
                    QHttpHeaders h = notModified.headers();
                    h.removeAll(QHttpHeaders::WellKnownHeader::ContentType);
                    h.append(QHttpHeaders::WellKnownHeader::ETag, etag);
                    h.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache");
                    if (varies)
                        h.append(QHttpHeaders::WellKnownHeader::Vary, "Accept-Encoding");
                    notModified.setHeaders(std::move(h));
                    responder.sendResponse(std::move(notModified));
                    return;
                }
                QHttpServerResponse file = QHttpServerResponse::fromFile(canon);
                QHttpHeaders h = file.headers();
                if (useGz) {
                    // The type is the plain file's (application/wasm matters:
                    // instantiateStreaming refuses anything else).
                    h.removeAll(QHttpHeaders::WellKnownHeader::ContentType);
                    h.append(QHttpHeaders::WellKnownHeader::ContentType,
                             QMimeDatabase().mimeTypeForFile(fi.fileName(),
                                 QMimeDatabase::MatchExtension).name().toLatin1());
                    h.append(QHttpHeaders::WellKnownHeader::ContentEncoding, "gzip");
                }
                if (varies)
                    h.append(QHttpHeaders::WellKnownHeader::Vary, "Accept-Encoding");
                h.append(QHttpHeaders::WellKnownHeader::ETag, etag);
                h.append(QHttpHeaders::WellKnownHeader::LastModified,
                         (mtime.toString(QStringLiteral("ddd, dd MMM yyyy HH:mm:ss"))
                          + QStringLiteral(" GMT")).toLatin1());
                // Always revalidate (never a stale max-age): cheap 304s, and
                // an embedded device's file is its own truth.
                h.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache");
                file.setHeaders(std::move(h));
                responder.sendResponse(std::move(file));
                return;
            }
            if (spa && req.method() == QHttpServerRequest::Method::Get
                && req.value("Accept").contains("text/html")) {
                if (spa->fallbackFn.isCallable()) {
                    QFuture<QHttpServerResponse> fut = dispatch(spa->fallbackFn, req, {});
                    if (fut.isFinished()) {
                        responder.sendResponse(fut.takeResult());
                        return;
                    }
                    // A Promise: the responder holds the connection until it settles.
                    auto held = std::make_shared<QHttpServerResponder>(std::move(responder));
                    fut.then(this, [held](QHttpServerResponse r) {
                        held->sendResponse(std::move(r));
                    });
                    return;
                }
                const QString f = QDir(spa->root).filePath(spa->fallback);
                if (QFileInfo(f).isFile()) {
                    responder.sendResponse(QHttpServerResponse::fromFile(f));
                    return;
                }
            }
            responder.sendResponse(QHttpServerResponse(SC::NotFound));
        });
}

// -----------------------------------------------------------------------------

quint16 JsHttpServer::listen(const QString& host, int port)
{
    if (m_tcp)
        return m_tcp->serverPort();

    // Qt 6.8 has no QHttpServer::listen(); bind a QTcpServer ourselves. Parented
    // to `this` so QObject cleanup owns it regardless of bind()'s own ownership.
    m_tcp = new QTcpServer(this);
    const QHostAddress addr = host.isEmpty() ? QHostAddress::Any : QHostAddress(host);
    if (!m_tcp->listen(addr, quint16(port)) || !m_server->bind(m_tcp)) {
        qWarning("HttpServer: failed to listen on %s:%d", qPrintable(host), port);
        delete m_tcp;
        m_tcp = nullptr;
        return 0;
    }
    retainTracker();
    return m_tcp->serverPort();
}

quint16 JsHttpServer::listenTls(const QString& certFile,
                                const QString& keyFile,
                                const QString& host,
                                int port,
                                const QString& keyAlgo,
                                const QString& passphrase)
{
    if (m_tcp)
        return m_tcp->serverPort();

    // Load the PEM certificate.
    QFile certf(certFile);
    if (!certf.open(QIODevice::ReadOnly)) {
        qWarning("HttpServer: cannot open certificate '%s'", qPrintable(certFile));
        return 0;
    }
    const QSslCertificate cert(&certf, QSsl::Pem);
    if (cert.isNull()) {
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
    cfg.setLocalCertificate(cert);
    cfg.setPrivateKey(key);

    // QSslServer IS a QTcpServer, so bind()/m_tcp handle it uniformly; the TLS
    // handshake is transparent to the wrapped QHttpServer.
    auto* ssl = new QSslServer(this);
    ssl->setSslConfiguration(cfg);
    m_tcp = ssl;

    const QHostAddress addr = host.isEmpty() ? QHostAddress::Any : QHostAddress(host);
    if (!ssl->listen(addr, quint16(port)) || !m_server->bind(ssl)) {
        qWarning("HttpServer: failed to listen (TLS) on %s:%d", qPrintable(host), port);
        delete ssl;
        m_tcp = nullptr;
        return 0;
    }
    retainTracker();
    return ssl->serverPort();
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

#include "js-http-server.moc"
