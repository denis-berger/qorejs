#pragma once

#include <QCommandLineParser>
#include <QObject>
#include <QString>
#include <QStringList>

class EventTracker;
class JsCommandLineOption;

// QCommandLineParser, a value type. process() is not Qt's: that never returns, but ends the program
// with an exit() that does nothing before the event loop runs. See hardExit() for how this one does.
class JsCommandLineParser : public QObject {
    Q_OBJECT

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsCommandLineParser() : QObject(nullptr) {}

    Q_INVOKABLE void    setApplicationDescription(const QString& description) { m_p.setApplicationDescription(description); }
    Q_INVOKABLE QString applicationDescription() const                        { return m_p.applicationDescription(); }

    Q_INVOKABLE void addHelpOption()    { m_p.addHelpOption(); m_hasHelp = true; }
    Q_INVOKABLE void addVersionOption() { m_p.addVersionOption(); m_hasVersion = true; }

    // Takes a JsCommandLineOption (quirk #12). False for a name that is taken.
    Q_INVOKABLE bool addOption(QObject* opt);

    Q_INVOKABLE void addPositionalArgument(const QString& name, const QString& description,
                                           const QString& syntax = QString()) {
        m_p.addPositionalArgument(name, description, syntax);
    }
    Q_INVOKABLE void clearPositionalArguments() { m_p.clearPositionalArguments(); }

    // Parses and leaves the rest to the script.
    Q_INVOKABLE bool        parse(const QStringList& arguments) { return m_p.parse(arguments); }
    Q_INVOKABLE QString     errorText() const                   { return m_p.errorText(); }
    Q_INVOKABLE QString     helpText() const                    { return m_p.helpText(); }
    Q_INVOKABLE bool        isSet(const QString& name) const    { return m_p.isSet(name); }
    Q_INVOKABLE QString     value(const QString& name) const    { return m_p.value(name); }
    Q_INVOKABLE QStringList values(const QString& name) const   { return m_p.values(name); }
    Q_INVOKABLE QStringList positionalArguments() const         { return m_p.positionalArguments(); }
    Q_INVOKABLE QStringList optionNames() const                 { return m_p.optionNames(); }
    Q_INVOKABLE QStringList unknownOptionNames() const          { return m_p.unknownOptionNames(); }

    // Parses; on help, version or an error prints and ends the script. False when there was nothing
    // of that. Without an argument it takes the script's `argv`, or the application's arguments
    // where a host defines none.
    Q_INVOKABLE bool process(const QStringList& arguments);
    Q_INVOKABLE bool process();

    // Print and end the script.
    Q_INVOKABLE void showHelp();
    Q_INVOKABLE void showVersion();

private:
    void hardExit(int code);

    static thread_local EventTracker* s_tracker;
    QCommandLineParser m_p;
    bool m_hasHelp    = false;  // only isSet("help") when registered (else Qt qWarnings)
    bool m_hasVersion = false;
};
