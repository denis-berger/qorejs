#include "js-http-server.h"
#include "event-tracker.h"

#include <QHostAddress>
#include <QHttpHeaders>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJSValueIterator>
#include <QPromise>
#include <QQmlEngine>
#include <QUrlQuery>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsHttpServer::s_tracker = nullptr;
thread_local QQmlEngine*   JsHttpServer::s_engine  = nullptr;

// -----------------------------------------------------------------------------

JsHttpServer::JsHttpServer(QObject* parent)
    : QObject(parent), m_server(new QHttpServer(this)) {}

JsHttpServer::~JsHttpServer()
{
    if (m_retained)
        releaseTracker();
}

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
    // The captured QJSValue holds a strong ref for the route's lifetime. The
    // functor signature (const QHttpServerRequest&) -> QHttpServerResponse is
    // the no-capture plain-pattern case; path captures are a v2 concern.
    // The functor always returns QFuture<QHttpServerResponse> so one route type
    // covers both sync (ready future) and async (pending future) handlers — the
    // return type is fixed at compile time and cannot vary per request.
    auto* rule = m_server->route(pathPattern, method,
        [this, handler](const QHttpServerRequest& req) -> QFuture<QHttpServerResponse> {
            return dispatch(handler, req);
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

QFuture<QHttpServerResponse> JsHttpServer::dispatch(const QJSValue& handler,
                                                    const QHttpServerRequest& req)
{
    using SC = QHttpServerResponse::StatusCode;
    if (!s_engine || !handler.isCallable())
        return readyFuture(QHttpServerResponse(SC::InternalServerError));

    const QJSValue result = handler.call(QJSValueList{buildRequestObject(req)});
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

QJSValue JsHttpServer::buildRequestObject(const QHttpServerRequest& req)
{
    QJSValue obj = s_engine->newObject();
    obj.setProperty(QStringLiteral("method"), methodToString(req.method()));
    obj.setProperty(QStringLiteral("path"), req.url().path());
    obj.setProperty(QStringLiteral("url"), req.url().toString());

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

            const QJSValue hdrs = result.property(QStringLiteral("headers"));
            if (hdrs.isObject()) {
                QHttpHeaders h;
                QJSValueIterator it(hdrs);
                while (it.hasNext()) {
                    it.next();
                    h.append(it.name().toUtf8(), it.value().toString().toUtf8());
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
}

void JsHttpServer::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
}

#include "js-http-server.moc"
