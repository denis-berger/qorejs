#pragma once

#include "http-connection.h"

#include <QHttpHeaders>
#include <QHttpServerResponder>
#include <QHttpServerResponse>
#include <QJSValue>
#include <QObject>
#include <QPointer>

#include <functional>
#include <optional>

class JsCaller;
class QQmlEngine;

// The answer to one request, given once: whole, from a file or in chunks. To HEAD
// it sends the headers alone, with the length the body would have. It can wait (a
// Promise, a stream) and must go before the QHttpServer it came from.
class HttpAnswer {
public:
    HttpAnswer(const QHttpServerRequest& request, QHttpServerResponder&& responder,
               HttpConnection* connection);

    void send(const QHttpServerResponse& response);
    void send(QHttpServerResponse::StatusCode status) { send(QHttpServerResponse(status)); }
    // Reads the file as the client takes it, not into memory. Its Content-Type
    // has to be in `headers`.
    void sendFile(const QString& path, const QHttpHeaders& headers);

    void beginChunked(const QHttpHeaders& headers, QHttpServerResponder::StatusCode status);
    void sendChunk(const QByteArray& chunk);
    void endChunked(const QByteArray& lastChunk);

    HttpConnection* connection() const { return m_connection; }

private:
    void done();

    std::optional<QHttpServerResponder> m_responder;   // empty once answered
    QPointer<HttpConnection>            m_connection;
    bool                                m_head;
};

// What a handler returned, as a response: the return-value contract of the
// documentation. A value that has no form as one is a 500 with a warning.
QHttpServerResponse toResponse(QQmlEngine& engine, JsCaller& call, const QJSValue& value);

// -----------------------------------------------------------------------------

// Calls back, once, when a JavaScript promise settles. JS side: resolve/reject.
class PromiseWatch : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const QJSValue&)>;
    PromiseWatch(Callback fulfilled, Callback rejected, QObject* parent)
        : QObject(parent), m_fulfilled(std::move(fulfilled)), m_rejected(std::move(rejected)) {}

    Q_INVOKABLE void resolve(const QJSValue& value)  { settle(m_fulfilled, value); }
    Q_INVOKABLE void reject(const QJSValue& reason)  { settle(m_rejected, reason); }

private:
    void settle(const Callback& callback, const QJSValue& value);

    Callback m_fulfilled, m_rejected;
    bool     m_settled = false;
};

// -----------------------------------------------------------------------------

// `res` of a stream() handler: an answer in chunks, over as many event-loop turns
// as it takes. It stays usable after its end or the client's leaving (a timer may
// still hold it); write() then does nothing and returns false.
class HttpStreamResponder : public QObject {
    Q_OBJECT
public:
    HttpStreamResponder(HttpAnswer&& answer, QObject* parent);

    // Begins the response. `typeOrHeaders`: a string mime type, or an object of
    // header name->value; omitted -> text/plain. Idempotent.
    Q_INVOKABLE void writeHead(int status, const QJSValue& typeOrHeaders = QJSValue());
    Q_INVOKABLE bool write(const QJSValue& chunk);
    Q_INVOKABLE void end(const QJSValue& chunk = QJSValue());

    // Bytes written but not yet taken by the client. A producer that ignores it
    // fills the memory at the pace of a slow client.
    Q_INVOKABLE qint64 bytesToWrite() const;

    // The handler threw: 500 if nothing was sent yet, else the connection closes
    // without the last chunk, which tells the client that the answer is incomplete.
    void fail();

signals:
    void bytesWritten(double bytes);
    void closed();              // the connection went before end()

private:
    void finish();

    std::optional<HttpAnswer> m_answer;     // empty once finished
    QPointer<HttpConnection>  m_connection;
    bool m_begun  = false;
    bool m_failed = false;                  // closing; nothing more is written
};
