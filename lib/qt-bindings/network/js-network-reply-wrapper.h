#pragma once

#include <QNetworkReply>
#include <QObject>

#include "js-args.h"

// Wrapper around a raw QNetworkReply* that re-exposes the useful interface
// as Q_INVOKABLE methods and forwards signals with clean types.
//
// V4 exposes only slots and Q_PROPERTY on raw QObject pointers returned
// from Q_INVOKABLE — regular public methods like readAll(), error(),
// errorString() and attribute() are invisible. This wrapper makes them
// accessible from JavaScript.
//
// While the request is in flight this is a child of the reply, which its manager
// owns. A finished reply belongs to the script: it is then a child of this
// wrapper, and both go when the script drops it. Otherwise a manager that lives
// as long as the process would keep every body it ever received.
class JsNetworkReplyWrapper : public QObject {
    Q_OBJECT

public:
    explicit JsNetworkReplyWrapper(QNetworkReply* reply);

    // Called once, when `finished` has been delivered.
    void settled();

    Q_INVOKABLE QByteArray readAll()            { return toScript(m_reply->readAll()); }
    Q_INVOKABLE QByteArray read(qint64 n)       { return toScript(m_reply->read(readSize(*m_reply, n))); }
    Q_INVOKABLE qint64 bytesAvailable() const   { return m_reply->bytesAvailable(); }
    Q_INVOKABLE int    error() const            { return int(m_reply->error()); }
    Q_INVOKABLE QString errorString() const     { return m_reply->errorString(); }
    Q_INVOKABLE QVariant attribute(int code) const {
        return m_reply->attribute(QNetworkRequest::Attribute(code));
    }
    // Convenience: HTTP status code (QNetworkRequest::HttpStatusCodeAttribute = 0).
    Q_INVOKABLE int statusCode() const {
        return m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    }
    // Response headers, as text (QByteArray would arrive as an ArrayBuffer).
    Q_INVOKABLE bool hasRawHeader(const QString& name) const { return m_reply->hasRawHeader(name.toLatin1()); }
    Q_INVOKABLE QString rawHeader(const QString& name) const {
        return QString::fromLatin1(m_reply->rawHeader(name.toLatin1()));
    }
    Q_INVOKABLE void abort() { m_reply->abort(); }
    Q_INVOKABLE void close() { m_reply->close(); }

signals:
    void finished();
    void errorOccurred(int error);
    void readyRead();
    void downloadProgress(qint64 received, qint64 total);

private:
    QNetworkReply* m_reply;
};
