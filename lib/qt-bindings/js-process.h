#pragma once

#include <QByteArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <atomic>

#include "gc-pin.h"
#include "js-args.h"

// JS-facing wrapper for QProcess. Constructor + re-exposed slots/getters.
// QProcess's Q_ENUMs (ProcessState, ExitStatus, ProcessError,
// ProcessChannelMode) surface through newQMetaObject unmirrored — inherited
// Q_ENUMs DO propagate on Qt 6.8.2 (verified, CLAUDE.md quirk #1). Mirroring
// them here is redundant; it was left over from the old blanket rule.
//
// A process that runs is pinned: collected, it would be killed. It does not keep the
// script running (docs/qorejs/07-async.md).
class JsProcess : public QProcess {
    Q_OBJECT

public:
    Q_INVOKABLE JsProcess();

    // ~QProcess kills a running child. That fits an object that goes away
    // while the program runs, not the end of the script: what it started and
    // did not wait for keeps running, as it does under a shell. The host sets
    // this just before it deletes the engine at exit.
    ~JsProcess() override {
        // ~QProcess kills and waits, and tells; m_gcPin is gone by then.
        disconnect(this, &QProcess::stateChanged, this, nullptr);
        if (s_leaveRunning && QProcess::state() != QProcess::NotRunning)
            setProcessState(QProcess::NotRunning);
    }
    static void leaveRunningOnDelete(bool on) { s_leaveRunning = on; }

    Q_INVOKABLE void start(const QString& program, const QStringList& args = QStringList()) {
        QProcess::start(program, args);
    }
    Q_INVOKABLE bool waitForStarted(int msecs = 30000)  { return QProcess::waitForStarted(msecs); }
    Q_INVOKABLE bool waitForFinished(int msecs = 30000) { return QProcess::waitForFinished(msecs); }
    Q_INVOKABLE QByteArray readAllStandardOutput()      { return toScript(QProcess::readAllStandardOutput()); }
    Q_INVOKABLE QByteArray readAllStandardError()       { return toScript(QProcess::readAllStandardError()); }
    // What the current read channel has: standard output unless setReadChannel(1).
    Q_INVOKABLE QByteArray readAll()                    { return toScript(QProcess::readAll()); }
    Q_INVOKABLE QByteArray readLine()                   { return toScript(QProcess::readLine()); }
    Q_INVOKABLE bool       canReadLine() const          { return QProcess::canReadLine(); }
    Q_INVOKABLE qint64     bytesAvailable() const       { return QProcess::bytesAvailable(); }
    Q_INVOKABLE void       setReadChannel(int channel) {
        QProcess::setReadChannel(channel == 1 ? QProcess::StandardError : QProcess::StandardOutput);
    }
    Q_INVOKABLE qint64     write(const QJSValue& d)   { return writeArg(*this, d); }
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

    // The whole environment, as a plain JS object {KEY: "value"}: an empty one starts
    // the program without any variable. Without this call it inherits ours. A null or
    // undefined value leaves the variable out.
    Q_INVOKABLE void setEnvironment(const QVariantMap& env);
    Q_INVOKABLE QVariantMap environment() const {
        QVariantMap out;
        const auto pe = QProcess::processEnvironment();
        for (const QString& k : pe.keys()) out.insert(k, pe.value(k));
        return out;
    }

    // Fire-and-forget, with the environment, the working directory and the files set on
    // this object. Returns the PID (>0) on success, -1 on failure, also while the object
    // runs a process of its own.
    Q_INVOKABLE qint64 startDetached(const QString& program,
                                     const QStringList& args = QStringList(),
                                     const QString& workingDir = QString());

private:
    GcPin m_gcPin;              // not collectable while the process runs (see gc-pin.h)
    static inline std::atomic<bool> s_leaveRunning { false };
};
