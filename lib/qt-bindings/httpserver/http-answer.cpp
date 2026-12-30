#include "http-answer.h"
#include "gc-pin.h"
#include "js-args.h"
#include "js-call.h"

#include <QFile>
#include <QHttpServerRequest>
#include <QJSValueIterator>
#include <QQmlEngine>

using WellKnown = QHttpHeaders::WellKnownHeader;

namespace {

// A body for HEAD: Qt announces its size and finds nothing to read. An unknown
// size (< 0) announces none.
//
// Qt 6.12 answers the next request of the connection when the body is at its end: not after an error,
// so reading gives 0 and not -1; and a sequential one ends with a last chunk, which is a body. So it
// is sequential for the headers only, until it is read.
class NoBody : public QIODevice {
public:
    explicit NoBody(qint64 size) : m_size(size) { open(QIODevice::ReadOnly); }
    bool   isSequential() const override { return m_size < 0 && !m_read; }
    qint64 size() const override         { return qMax<qint64>(0, m_size); }
    qint64 bytesAvailable() const override { return 0; }
    bool   atEnd() const override        { return true; }

protected:
    qint64 readData(char*, qint64) override        { m_read = true; return 0; }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    qint64 m_size;
    bool   m_read = false;
};

// { name: value }. A Content-Type in there wins over one already set.
void addHeaders(QHttpHeaders& headers, const QJSValue& object)
{
    QJSValueIterator it(object);
    while (it.hasNext()) {
        it.next();
        const QByteArray name = it.name().toUtf8();
        if (name.compare("content-type", Qt::CaseInsensitive) == 0)
            headers.removeAll(WellKnown::ContentType);
        headers.append(name, it.value().toString().toUtf8());
    }
}

} // namespace

// -----------------------------------------------------------------------------

HttpAnswer::HttpAnswer(const QHttpServerRequest& request, QHttpServerResponder&& responder,
                       HttpConnection* connection)
    : m_responder(std::move(responder)), m_connection(connection),
      m_head(request.method() == QHttpServerRequest::Method::Head) {}

void HttpAnswer::done()
{
    m_responder.reset();
    if (m_connection)
        m_connection->answered();
}

void HttpAnswer::send(const QHttpServerResponse& response)
{
    if (!m_responder)
        return;
    // Qt adds the Content-Length itself, beside one a handler may have set.
    QHttpHeaders headers = response.headers();
    bool given = false;
    const qint64 length = headers.value(WellKnown::ContentLength).toByteArray().toLongLong(&given);
    headers.removeAll(WellKnown::ContentLength);

    if (m_head)
        m_responder->write(new NoBody(given ? length : response.data().size()),
                           headers, response.statusCode());
    else
        m_responder->write(response.data(), headers, response.statusCode());
    done();
}

void HttpAnswer::sendFile(const QString& path, const QHttpHeaders& headers)
{
    if (!m_responder)
        return;
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly)) {
        send(QHttpServerResponse::StatusCode::NotFound);
        return;
    }
    if (m_head) {
        m_responder->write(new NoBody(file->size()), headers);
        done();
        return;
    }
    // Qt deletes the file when the last of it is written, or the client left.
    if (m_connection)
        QObject::connect(file.get(), &QObject::destroyed,
                         m_connection, &HttpConnection::answered);
    m_responder->write(file.release(), headers);
    m_responder.reset();
    if (m_connection)
        m_connection->sendingFile();
}

// -----------------------------------------------------------------------------

void HttpAnswer::beginChunked(const QHttpHeaders& headers, QHttpServerResponder::StatusCode status)
{
    if (m_responder && m_head)
        m_responder->write(new NoBody(-1), headers, status);
    else if (m_responder)
        m_responder->writeBeginChunked(headers, status);
}

void HttpAnswer::sendChunk(const QByteArray& chunk)
{
    // An empty chunk would be the last one.
    if (m_responder && !m_head && !chunk.isEmpty())
        m_responder->writeChunk(chunk);
}

void HttpAnswer::endChunked(const QByteArray& lastChunk)
{
    if (m_responder && !m_head)
        m_responder->writeEndChunked(lastChunk);
    done();
}

// -----------------------------------------------------------------------------

// `value` as JSON text; nothing, with a warning, when it has none.
static std::optional<QByteArray> toJson(QQmlEngine& engine, JsCaller& call, const QJSValue& value)
{
    const QJSValue stringify = engine.globalObject().property(QStringLiteral("JSON"))
                                                    .property(QStringLiteral("stringify"));
    const JsOutcome out = call(stringify, { value });
    if (!out.threw && out.value.isString())
        return out.value.toString().toUtf8();
    qWarning("HttpServer: a route handler returned a value that has no JSON form%s",
             out.threw ? qPrintable(QStringLiteral(": ") + out.summary()) : "");
    return std::nullopt;
}

QHttpServerResponse toResponse(QQmlEngine& engine, JsCaller& call, const QJSValue& value)
{
    using SC = QHttpServerResponse::StatusCode;

    if (value.isUndefined() || value.isNull())
        return QHttpServerResponse(SC::NoContent);
    if (!value.isObject())      // string, number, boolean
        return QHttpServerResponse(value.toString().toUtf8(), SC::Ok);
    if (const auto bytes = bytesOf(value))
        return QHttpServerResponse(QByteArray("application/octet-stream"), *bytes, SC::Ok);

    // A descriptor has at least one of these keys. Any other object and any array is JSON.
    const auto has = [&value](const char* key) {
        return !value.property(QString::fromLatin1(key)).isUndefined();
    };
    if (value.isArray() || !(has("status") || has("body") || has("headers") || has("type"))) {
        const auto json = toJson(engine, call, value);
        return json ? QHttpServerResponse(QByteArray("application/json"), *json, SC::Ok)
                    : QHttpServerResponse(SC::InternalServerError);
    }

    int status = value.property(QStringLiteral("status")).toInt();
    if (status <= 0)
        status = 200;

    QByteArray body, mime = "text/plain";
    const QJSValue bodyV = value.property(QStringLiteral("body"));
    if (const auto bytes = bytesOf(bodyV)) {
        body = *bytes;
    } else if (bodyV.isObject()) {
        const auto json = toJson(engine, call, bodyV);
        if (!json)
            return QHttpServerResponse(SC::InternalServerError);
        body = *json;
        mime = "application/json";
    } else if (!bodyV.isUndefined() && !bodyV.isNull()) {
        body = bodyV.toString().toUtf8();
    }
    const QJSValue typeV = value.property(QStringLiteral("type"));
    if (typeV.isString())
        mime = typeV.toString().toUtf8();

    QHttpServerResponse response(mime, body, SC(status));
    const QJSValue headersV = value.property(QStringLiteral("headers"));
    if (headersV.isObject()) {
        QHttpHeaders headers = response.headers();
        addHeaders(headers, headersV);
        response.setHeaders(std::move(headers));
    }
    return response;
}

// -----------------------------------------------------------------------------

void PromiseWatch::settle(const Callback& callback, const QJSValue& value)
{
    if (m_settled)
        return;
    m_settled = true;
    callback(value);
    deleteLater();
}

// -----------------------------------------------------------------------------

HttpStreamResponder::HttpStreamResponder(HttpAnswer&& answer, QObject* parent)
    : QObject(parent), m_answer(std::move(answer)), m_connection(m_answer->connection())
{
    if (!m_connection)
        return;
    connect(m_connection, &HttpConnection::bytesWritten, this,
            [this](qint64 n) { emit bytesWritten(double(n)); });
    connect(m_connection, &HttpConnection::closed, this, [this] {
        m_answer.reset();
        emit closed();
        finish();
    });
}

void HttpStreamResponder::finish()
{
    m_answer.reset();
    if (m_connection)           // it goes on, with the client's next request
        disconnect(m_connection, nullptr, this, nullptr);
    handToScript(this);
}

void HttpStreamResponder::writeHead(int status, const QJSValue& typeOrHeaders)
{
    if (m_begun || !m_answer)
        return;
    m_begun = true;
    QHttpHeaders headers;
    if (typeOrHeaders.isObject())
        addHeaders(headers, typeOrHeaders);
    else
        headers.append(WellKnown::ContentType, typeOrHeaders.isString()
                           ? typeOrHeaders.toString().toUtf8() : QByteArray("text/plain"));
    m_answer->beginChunked(headers, QHttpServerResponder::StatusCode(status > 0 ? status : 200));
}

bool HttpStreamResponder::write(const QJSValue& chunk)
{
    if (!m_answer || m_failed)
        return false;
    writeHead(200);
    m_answer->sendChunk(bytesOrText(chunk));
    return true;
}

void HttpStreamResponder::end(const QJSValue& chunk)
{
    if (!m_answer || m_failed)
        return;
    writeHead(200);
    m_answer->endChunked(chunk.isUndefined() || chunk.isNull() ? QByteArray()
                                                               : bytesOrText(chunk));
    finish();
}

qint64 HttpStreamResponder::bytesToWrite() const
{
    return m_answer && m_connection ? m_connection->bytesToWrite() : 0;
}

void HttpStreamResponder::fail()
{
    if (!m_answer)
        return;
    if (m_begun && m_connection) {
        m_failed = true;
        m_connection->hangUp();     // finish() follows with `closed`
        return;
    }
    if (!m_begun)
        m_answer->send(QHttpServerResponse::StatusCode::InternalServerError);
    finish();
}
