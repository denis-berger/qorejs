#include "js-process.h"

// -----------------------------------------------------------------------------

JsProcess::JsProcess()
{
    connect(this, &QProcess::stateChanged, this, [this](QProcess::ProcessState state) {
        if (state == QProcess::NotRunning)
            m_gcPin.unpin(this);
        else
            m_gcPin.pin(this);
    });
}

// -----------------------------------------------------------------------------

void JsProcess::setEnvironment(const QVariantMap& env)
{
    QProcessEnvironment pe;
    for (auto it = env.cbegin(); it != env.cend(); ++it) {
        if (it.value().isValid() && !it.value().isNull())
            pe.insert(it.key(), it.value().toString());
    }
    QProcess::setProcessEnvironment(pe);
}

// -----------------------------------------------------------------------------

qint64 JsProcess::startDetached(const QString& program, const QStringList& args,
                                const QString& workingDir)
{
    // Qt's static overload would know nothing of what was set on this object.
    const QString usual = QProcess::workingDirectory();
    if (!workingDir.isEmpty())
        QProcess::setWorkingDirectory(workingDir);
    QProcess::setProgram(program);
    QProcess::setArguments(args);
    qint64 pid = -1;
    const bool ok = QProcess::startDetached(&pid);
    QProcess::setWorkingDirectory(usual);
    return ok ? pid : -1;
}
