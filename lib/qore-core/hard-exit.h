#pragma once

#include <QJSValue>
#include <QString>

// Hard (synchronous) script abort carrying an exit code.
//
// The deferred `exit()` global is a *request* queued for the next loop
// iteration (quirk #7), so code after it — and after
// QCommandLineParser::process() --help/--version, which used to route through
// exit() — keeps running to the end of the current engine.evaluate(). A hard
// exit instead throws a tagged error that unwinds the rest of the evaluate at
// once, and exitCodeOf() (lib/qore-runtime/runner.cpp) returns the carried code
// silently (no "Uncaught ..." print). main() then returns that code WITHOUT
// entering the event loop — a genuinely synchronous, terminal abort.
//
// In a callback (a timer, a signal, a promise) the throw ends only that callback, so
// QCommandLineParser asks for a deferred exit() as well, and whoever reports what a
// callback threw stays silent about this. exit() itself stays deferred: its callers
// expect a request, not an abort. See plans/done/015-hard-exit.md.

namespace qorejs {

// "\x01" makes collision with a user-thrown error effectively impossible
// (and keeps the tag out of any realistic message text).
inline constexpr const char kHardExitPrefix[] = "\x01qorejs-hard-exit:";

// The sentinel message for a hard exit carrying `code`.
inline QString hardExitMessage(int code)
{
    return QString::fromLatin1(kHardExitPrefix) + QString::number(code);
}

// The exit code carried by a hard-exit sentinel `message`, or -1 if `message`
// is not a hard-exit sentinel. Requires the suffix to be a clean integer.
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
