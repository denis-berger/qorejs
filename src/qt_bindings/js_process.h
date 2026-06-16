#pragma once

#include <QByteArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// JS-facing wrapper for QProcess. Constructor + re-exposed slots/getters.
// Enums (ProcessState, ExitStatus, ProcessError, ProcessChannelMode) are
// mirrored from the base class so they surface through newQMetaObject —
// inherited Q_ENUMs don't propagate that way.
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

    enum ProcessChannelMode {
        SeparateChannels       = QProcess::SeparateChannels,
        MergedChannels         = QProcess::MergedChannels,
        ForwardedChannels      = QProcess::ForwardedChannels,
        ForwardedOutputChannel = QProcess::ForwardedOutputChannel,
        ForwardedErrorChannel  = QProcess::ForwardedErrorChannel,
    };
    Q_ENUM(ProcessChannelMode)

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

    // Channel routing.
    Q_INVOKABLE void setProcessChannelMode(int mode) {
        QProcess::setProcessChannelMode(QProcess::ProcessChannelMode(mode));
    }
    Q_INVOKABLE int  processChannelMode() const { return QProcess::processChannelMode(); }

    // File redirection — handy for daemonising and log capture.
    Q_INVOKABLE void setStandardInputFile(const QString& path)  { QProcess::setStandardInputFile(path); }
    Q_INVOKABLE void setStandardOutputFile(const QString& path,
                                           int mode = int(QIODevice::Truncate)) {
        QProcess::setStandardOutputFile(path, QIODevice::OpenMode(mode));
    }
    Q_INVOKABLE void setStandardErrorFile(const QString& path,
                                          int mode = int(QIODevice::Truncate)) {
        QProcess::setStandardErrorFile(path, QIODevice::OpenMode(mode));
    }

    // Environment — accept a plain JS object {KEY: "value"} mapped via QVariantMap.
    // Pass nothing / empty object to inherit the parent's environment.
    Q_INVOKABLE void setEnvironment(const QVariantMap& env) {
        QProcessEnvironment pe;
        for (auto it = env.cbegin(); it != env.cend(); ++it)
            pe.insert(it.key(), it.value().toString());
        QProcess::setProcessEnvironment(pe);
    }
    Q_INVOKABLE QVariantMap environment() const {
        QVariantMap out;
        const auto pe = QProcess::processEnvironment();
        for (const QString& k : pe.keys()) out.insert(k, pe.value(k));
        return out;
    }

    // Fire-and-forget. Returns the PID (>0) on success, -1 on failure.
    // Static-style invocation `QProcess.startDetached(prog, args)` would
    // require namespace-style binding; instance-method is enough for v0.1.
    Q_INVOKABLE qint64 startDetached(const QString& program,
                                     const QStringList& args = QStringList(),
                                     const QString& workingDir = QString()) {
        qint64 pid = -1;
        const bool ok = QProcess::startDetached(program, args, workingDir, &pid);
        return ok ? pid : -1;
    }
};
