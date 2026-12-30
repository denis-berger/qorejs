#pragma once

#include <QSerialPort>
#include <QtQmlIntegration>
#include "gc-pin.h"
#include "js-args.h"

class EventTracker;
class QSocketNotifier;

// QSerialPort for scripts. It keeps the process while it is open.
//
// A device that goes away (an unplugged adapter) ends in one errorOccurred(ResourceError)
// and a closed port. Qt only sees that there is nothing to read, over and over.
//
// OpenModeFlag is repeated here, since QIODevice declares it without a Q_ENUM. The other enums are
// inherited.
class JsSerialPort : public QSerialPort {
    Q_OBJECT
    QML_NAMED_ELEMENT(SerialPort)

public:
    enum OpenModeFlag {
        NotOpen    = QIODevice::NotOpen,
        ReadOnly   = QIODevice::ReadOnly,
        WriteOnly  = QIODevice::WriteOnly,
        ReadWrite  = QIODevice::ReadWrite,
        Unbuffered = QIODevice::Unbuffered,
    };
    Q_ENUM(OpenModeFlag)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsSerialPort();
    Q_INVOKABLE explicit JsSerialPort(const QString& portName);
    ~JsSerialPort() override;

    Q_INVOKABLE void    setPortName(const QString& name) { QSerialPort::setPortName(name); }
    Q_INVOKABLE QString portName() const                 { return QSerialPort::portName(); }

    // `mode`: QSerialPort.ReadOnly, WriteOnly or ReadWrite.
    Q_INVOKABLE bool open(int mode = QIODevice::ReadWrite);
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isOpen() const { return QIODevice::isOpen(); }

    Q_INVOKABLE bool setBaudRate(int baudRate) { return QSerialPort::setBaudRate(baudRate); }
    Q_INVOKABLE int  baudRate() const          { return QSerialPort::baudRate(); }
    Q_INVOKABLE bool setDataBits(int dataBits) { return QSerialPort::setDataBits(QSerialPort::DataBits(dataBits)); }
    Q_INVOKABLE int  dataBits() const          { return QSerialPort::dataBits(); }
    Q_INVOKABLE bool setParity(int parity)     { return QSerialPort::setParity(QSerialPort::Parity(parity)); }
    Q_INVOKABLE int  parity() const            { return QSerialPort::parity(); }
    Q_INVOKABLE bool setStopBits(int stopBits) { return QSerialPort::setStopBits(QSerialPort::StopBits(stopBits)); }
    Q_INVOKABLE int  stopBits() const          { return QSerialPort::stopBits(); }
    Q_INVOKABLE bool setFlowControl(int fc)    { return QSerialPort::setFlowControl(QSerialPort::FlowControl(fc)); }
    Q_INVOKABLE int  flowControl() const       { return QSerialPort::flowControl(); }

    Q_INVOKABLE bool setDataTerminalReady(bool set) { return QSerialPort::setDataTerminalReady(set); }
    Q_INVOKABLE bool isDataTerminalReady()          { return QSerialPort::isDataTerminalReady(); }
    Q_INVOKABLE bool setRequestToSend(bool set)     { return QSerialPort::setRequestToSend(set); }
    Q_INVOKABLE bool isRequestToSend()              { return QSerialPort::isRequestToSend(); }

    Q_INVOKABLE bool flush()                  { return QSerialPort::flush(); }
    Q_INVOKABLE bool clear()                  { return QSerialPort::clear(QSerialPort::AllDirections); }
    Q_INVOKABLE int  error() const
        { return m_lost ? QSerialPort::ResourceError : QSerialPort::error(); }
    Q_INVOKABLE void clearError()             { m_lost = false; QSerialPort::clearError(); }
    Q_INVOKABLE QString errorString() const   { return QIODevice::errorString(); }

    // Plain methods in Qt, which scripts cannot call.
    Q_INVOKABLE QByteArray readAll()                   { return toScript(QIODevice::readAll()); }
    Q_INVOKABLE QByteArray read(qint64 maxSize)        { return toScript(QIODevice::read(readSize(*this, maxSize))); }
    Q_INVOKABLE QByteArray readLine()                  { return toScript(QIODevice::readLine()); }
    Q_INVOKABLE bool       canReadLine() const         { return QSerialPort::canReadLine(); }
    Q_INVOKABLE qint64     write(const QJSValue& d)    { return writeArg(*this, d); }
    Q_INVOKABLE qint64     bytesAvailable() const      { return QIODevice::bytesAvailable(); }
    Q_INVOKABLE qint64     bytesToWrite() const        { return QSerialPort::bytesToWrite(); }
    Q_INVOKABLE bool       atEnd() const               { return QIODevice::atEnd(); }
    Q_INVOKABLE bool       waitForReadyRead(int msecs = 30000)    { return QSerialPort::waitForReadyRead(msecs); }
    Q_INVOKABLE bool       waitForBytesWritten(int msecs = 30000) { return QSerialPort::waitForBytesWritten(msecs); }

private:
    void checkHangup();
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;
    QSocketNotifier* m_hangup = nullptr;
    bool m_lost     = false;    // the device went away while the port was open
    KeepAlive m_alive;          // while it is open
};
