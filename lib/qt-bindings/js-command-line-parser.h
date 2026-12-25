#pragma once

#include <QCommandLineParser>
#include <QObject>
#include <QString>
#include <QStringList>

class JsCommandLineOption;

// JS-facing wrapper for QCommandLineParser (value type, QObject-with-member —
// CLAUDE.md value-type pattern, mirroring js-dir.h / js-elapsed-timer.h).
// Surfaces QCommandLineParser's API plus qorejs-specific auto-help.
//
// process(argv?) is the "auto help" entry point: on --help it prints helpText()
// to stdout and exits(0); on --version it prints the version and exits(0); on a
// parse error it prints errorText()+helpText() to stderr and exits(1). We do NOT
// call Qt's own process()/showHelp() — they are Q_NORETURN and invoke
// QCoreApplication::exit() internally, which is a no-op before the event loop
// runs (quirk #7) and falling off a [[noreturn]] is UB. The public helpText()
// (Qt 6.8) lets us build the same behavior safely; the exit itself is deferred
// via QTimer::singleShot(0, …) so it lands once the loop spins, mirroring
// lib/qore-runtime/exit.cpp. process() with no argv uses
// QCoreApplication::arguments() (host-portable — works under qoreml/embed,
// which define no JS `argv`).
class JsCommandLineParser : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsCommandLineParser() : QObject(nullptr) {}

    Q_INVOKABLE void    setApplicationDescription(const QString& description) { m_p.setApplicationDescription(description); }
    Q_INVOKABLE QString applicationDescription() const                        { return m_p.applicationDescription(); }

    Q_INVOKABLE void addHelpOption()    { m_p.addHelpOption(); m_hasHelp = true; }
    Q_INVOKABLE void addVersionOption() { m_p.addVersionOption(); m_hasVersion = true; }

    // Accepts a JsCommandLineOption* (QObject*) since wrappers can't be passed
    // as typed refs (quirk #12). Returns false on a duplicate/conflicting name,
    // matching QCommandLineParser::addOption.
    Q_INVOKABLE bool addOption(QObject* opt);

    Q_INVOKABLE void addPositionalArgument(const QString& name, const QString& description,
                                           const QString& syntax = QString()) {
        m_p.addPositionalArgument(name, description, syntax);
    }
    Q_INVOKABLE void clearPositionalArguments() { m_p.clearPositionalArguments(); }

    // Non-exiting parse; query helpers.
    Q_INVOKABLE bool        parse(const QStringList& arguments) { return m_p.parse(arguments); }
    Q_INVOKABLE QString     errorText() const                   { return m_p.errorText(); }
    Q_INVOKABLE QString     helpText() const                    { return m_p.helpText(); }
    Q_INVOKABLE bool        isSet(const QString& name) const    { return m_p.isSet(name); }
    Q_INVOKABLE QString     value(const QString& name) const    { return m_p.value(name); }
    Q_INVOKABLE QStringList values(const QString& name) const   { return m_p.values(name); }
    Q_INVOKABLE QStringList positionalArguments() const         { return m_p.positionalArguments(); }
    Q_INVOKABLE QStringList optionNames() const                 { return m_p.optionNames(); }
    Q_INVOKABLE QStringList unknownOptionNames() const          { return m_p.unknownOptionNames(); }

    // Auto-help. parse + handle help/version/error with deferred exit.
    // Returns true when it scheduled an exit (help/version/error) so a caller
    // can `if (p.process(argv)) return;` from a main() and not run the script
    // body after a help/error — necessary because the exit is deferred
    // (qorejs-wide; see plans/done/015-hard-exit.md), so code after process() otherwise
    // still runs. Returns false on a clean parse.
    Q_INVOKABLE bool process(const QStringList& arguments);
    Q_INVOKABLE bool process();  // QCoreApplication::arguments()

    // Explicit print-and-exit forms.
    Q_INVOKABLE void showHelp();
    Q_INVOKABLE void showVersion();

private:
    QCommandLineParser m_p;
    bool m_hasHelp    = false;  // only isSet("help") when registered (else Qt qWarnings)
    bool m_hasVersion = false;
};
