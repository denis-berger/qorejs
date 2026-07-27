#pragma once

#include <QSerialPort>
#include <QtQmlIntegration>
#include "gc-pin.h"

class EventTracker;

// JS/QML-facing QSerialPort wrapper (pyserial / Node serialport equivalent —
// roadmap #15). Retains the auto-quit tracker while the port is open so a
// script driving a UART via readyRead/.connect() or signalToPromise doesn't
// auto-quit before the conversation finishes.
//
// QSerialPort / QIODevice enums are mirrored here — inherited Q_ENUMs don't
// propagate through newQMetaObject() (V4 quirk #1).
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

    enum BaudRate {
        Baud1200   = QSerialPort::Baud1200,
        Baud2400   = QSerialPort::Baud2400,
        Baud4800   = QSerialPort::Baud4800,
        Baud9600   = QSerialPort::Baud9600,
        Baud19200  = QSerialPort::Baud19200,
        Baud38400  = QSerialPort::Baud38400,
        Baud57600  = QSerialPort::Baud57600,
        Baud115200 = QSerialPort::Baud115200,
    };
    Q_ENUM(BaudRate)

    enum DataBits {
        Data5 = QSerialPort::Data5,
        Data6 = QSerialPort::Data6,
        Data7 = QSerialPort::Data7,
        Data8 = QSerialPort::Data8,
    };
    Q_ENUM(DataBits)

    enum Parity {
        NoParity    = QSerialPort::NoParity,
        EvenParity  = QSerialPort::EvenParity,
        OddParity   = QSerialPort::OddParity,
        SpaceParity = QSerialPort::SpaceParity,
        MarkParity  = QSerialPort::MarkParity,
    };
    Q_ENUM(Parity)

    enum StopBits {
        OneStop        = QSerialPort::OneStop,
        OneAndHalfStop = QSerialPort::OneAndHalfStop,
        TwoStop        = QSerialPort::TwoStop,
    };
    Q_ENUM(StopBits)

    enum FlowControl {
        NoFlowControl       = QSerialPort::NoFlowControl,
        HardwareControl     = QSerialPort::HardwareControl,
        SoftwareControl     = QSerialPort::SoftwareControl,
    };
    Q_ENUM(FlowControl)

    enum Direction {
        Input         = QSerialPort::Input,
        Output        = QSerialPort::Output,
        AllDirections = QSerialPort::AllDirections,
    };
    Q_ENUM(Direction)

    enum SerialPortError {
        NoError                   = QSerialPort::NoError,
        DeviceNotFoundError       = QSerialPort::DeviceNotFoundError,
        PermissionError           = QSerialPort::PermissionError,
        OpenError                 = QSerialPort::OpenError,
        NotOpenError              = QSerialPort::NotOpenError,
        WriteError                = QSerialPort::WriteError,
        ReadError                 = QSerialPort::ReadError,
        ResourceError             = QSerialPort::ResourceError,
        UnsupportedOperationError = QSerialPort::UnsupportedOperationError,
        TimeoutError              = QSerialPort::TimeoutError,
        UnknownError              = QSerialPort::UnknownError,
    };
    Q_ENUM(SerialPortError)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsSerialPort();
    Q_INVOKABLE explicit JsSerialPort(const QString& portName);
    ~JsSerialPort() override;

    Q_INVOKABLE void    setPortName(const QString& name) { QSerialPort::setPortName(name); }
    Q_INVOKABLE QString portName() const                 { return QSerialPort::portName(); }

    // Opens the port and (on success) retains the tracker. Pass an OpenMode
    // flag (QSerialPort.ReadWrite, …); defaults to ReadWrite.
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
    Q_INVOKABLE int  error() const            { return QSerialPort::error(); }
    Q_INVOKABLE void clearError()             { QSerialPort::clearError(); }
    Q_INVOKABLE QString errorString() const   { return QIODevice::errorString(); }

    // QIODevice methods re-exposed as Q_INVOKABLE — V4 can't call plain public
    // methods, only Q_INVOKABLE, slots, and properties (quirk #16).
    Q_INVOKABLE QByteArray readAll()                   { return QIODevice::readAll(); }
    Q_INVOKABLE QByteArray read(qint64 maxSize)        { return QIODevice::read(maxSize); }
    Q_INVOKABLE QByteArray readLine()                  { return QIODevice::readLine(); }
    Q_INVOKABLE qint64     write(const QByteArray& d)  { return QIODevice::write(d); }
    Q_INVOKABLE qint64     bytesAvailable() const      { return QIODevice::bytesAvailable(); }
    Q_INVOKABLE qint64     bytesToWrite() const        { return QSerialPort::bytesToWrite(); }
    Q_INVOKABLE bool       atEnd() const               { return QIODevice::atEnd(); }
    Q_INVOKABLE bool       waitForReadyRead(int msecs = 30000)    { return QIODevice::waitForReadyRead(msecs); }
    Q_INVOKABLE bool       waitForBytesWritten(int msecs = 30000) { return QSerialPort::waitForBytesWritten(msecs); }

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
