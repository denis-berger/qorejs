#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantMap>

// A transport of JsRttSession. The one over the J-Link library has to poll, RTT tells nobody that
// there is data; the one over TCP must not, a socket does tell. So the timer is in the subclass.
class RttBackend : public QObject {
    Q_OBJECT

public:
    explicit RttBackend(QObject* parent = nullptr) : QObject(parent) {}
    ~RttBackend() override = default;

    // `opts` are checked by the session. False with *err on failure, never fatal().
    virtual bool open(const QVariantMap& opts, QString* err) = 0;

    // Emits neither fatal() nor warning().
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    // For every channel of the session, before and after open().
    virtual void registerChannel(int up, int down) = 0;

    // Bytes to the device's down channel. All of them are taken (and may wait for the
    // target), or none: returns the count, or -1 when the channel is not writable or
    // the link is not open.
    virtual qint64 write(int down, const QByteArray& data) = 0;

    // For a status bar: "/opt/SEGGER/.../libjlinkarm.so (V9.24a)", "127.0.0.1 ch0:9090 ch1:9091".
    virtual QString describe() const = 0;

    // For a backend that polls.
    virtual void setPollInterval(int ms) { Q_UNUSED(ms) }

signals:
    // As read.
    void dataRead(int up, const QByteArray& raw);

    // The link is still up.
    void warning(const QString& message);

    // The link is down, the backend has stopped itself. At most once per open().
    void fatal(const QString& message);
};
