#pragma once

#include <QByteArray>
#include <QProcess>
#include <QString>
#include <QStringList>

// JS-facing wrapper for QProcess. Constructor + re-exposed slots/getters.
// Enums (ProcessState, ExitStatus, ProcessError) are mirrored from the
// base class so they surface through newQMetaObject — inherited Q_ENUMs
// don't propagate that way.
class JsProcess : public QProcess {
    Q_OBJECT
public:
    enum ProcessState {
        NotRunning = QProcess::NotRunning,
        Starting   = QProcess::Starting,
        Running    = QProcess::Running,
    };
    Q_ENUM(ProcessState)

    enum ExitStatus {
        NormalExit = QProcess::NormalExit,
        CrashExit  = QProcess::CrashExit,
    };
    Q_ENUM(ExitStatus)

    enum ProcessError {
        FailedToStart = QProcess::FailedToStart,
        Crashed       = QProcess::Crashed,
        Timedout      = QProcess::Timedout,
        WriteError    = QProcess::WriteError,
        ReadError     = QProcess::ReadError,
        UnknownError  = QProcess::UnknownError,
    };
    Q_ENUM(ProcessError)

    Q_INVOKABLE JsProcess() = default;

    Q_INVOKABLE void start(const QString& program, const QStringList& args) {
        QProcess::start(program, args);
    }
    Q_INVOKABLE bool waitForStarted(int msecs = 30000)  { return QProcess::waitForStarted(msecs); }
    Q_INVOKABLE bool waitForFinished(int msecs = 30000) { return QProcess::waitForFinished(msecs); }
    Q_INVOKABLE QByteArray readAllStandardOutput()      { return QProcess::readAllStandardOutput(); }
    Q_INVOKABLE QByteArray readAllStandardError()       { return QProcess::readAllStandardError(); }
    Q_INVOKABLE qint64     write(const QByteArray& d)   { return QProcess::write(d); }
    Q_INVOKABLE void       closeWriteChannel()          { QProcess::closeWriteChannel(); }
    Q_INVOKABLE void       terminate()                  { QProcess::terminate(); }
    Q_INVOKABLE void       kill()                       { QProcess::kill(); }
    Q_INVOKABLE int        exitCode() const             { return QProcess::exitCode(); }
    Q_INVOKABLE int        exitStatus() const           { return QProcess::exitStatus(); }
    Q_INVOKABLE int        state() const                { return QProcess::state(); }
    Q_INVOKABLE int        error() const                { return QProcess::error(); }
    Q_INVOKABLE qint64     processId() const            { return QProcess::processId(); }
    Q_INVOKABLE QString    workingDirectory() const     { return QProcess::workingDirectory(); }
    Q_INVOKABLE void       setWorkingDirectory(const QString& d) { QProcess::setWorkingDirectory(d); }
    Q_INVOKABLE QString    errorString() const          { return QProcess::errorString(); }
};
