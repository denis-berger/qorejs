#pragma once

#include <QJSValue>
#include <QString>

// Ends a script at once, with an exit code: an error with a mark in its message that unwinds the whole
// evaluate(). exitCodeOf() (lib/qore-runtime/runner.cpp) knows the mark and returns the code without a
// word, and main() ends without the event loop. QCommandLineParser does that in process() for --help,
// --version and errors. exit() is a request for later instead (quirk #7), as its callers expect.
//
// In a callback (a timer, a signal, a promise) the throw ends only that callback, so
// QCommandLineParser asks for a deferred exit() as well, and whoever reports what a
// callback threw stays silent about this. See plans/done/015-hard-exit.md.

namespace qorejs {

// No script throws a "\x01" by itself.
inline constexpr const char kHardExitPrefix[] = "\x01qorejs-hard-exit:";

// The sentinel message for a hard exit carrying `code`.
inline QString hardExitMessage(int code)
{
    return QString::fromLatin1(kHardExitPrefix) + QString::number(code);
}

// The exit code in `message`, -1 if it is not that of a hard exit.
inline int hardExitCode(const QString& message)
{
    const auto prefix = QString::fromLatin1(kHardExitPrefix);
    if (!message.startsWith(prefix))
        return -1;
    bool ok = false;
    int code = message.mid(prefix.length()).toInt(&ok);
    return ok ? code : -1;
}

// The same for what a script threw.
inline int hardExitCode(const QJSValue& thrown)
{
    return thrown.isError()
        ? hardExitCode(thrown.property(QStringLiteral("message")).toString()) : -1;
}

} // namespace qorejs
