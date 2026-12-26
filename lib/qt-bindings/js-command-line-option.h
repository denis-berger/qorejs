#pragma once

#include <QCommandLineOption>
#include <QObject>
#include <QString>
#include <QStringList>

// JS-facing wrapper for QCommandLineOption. QCommandLineOption is a value type
// (no QObject base), so this wrapper holds a member and exposes a C++-side
// accessor (opt()) that QCommandLineParser.addOption() uses to pull the wrapped
// value — wrapper objects can't be passed as typed C++ refs (CLAUDE.md quirk
// #12), so the parser takes a QObject* and qobject_casts.
//
// Constructors mirror Qt's (distinct first-arg type, string vs string-list;
// same-arity-different-type overloads resolve correctly on Qt 6.8.2 — quirk
// #11 — but each is exercised by tests/test-command-line-parser.js):
//   new QCommandLineOption("verbose")            or a list of names
//   new QCommandLineOption("verbose", "verbose logging")
//   new QCommandLineOption(["v", "verbose"], "verbose logging")
//   new QCommandLineOption(["o", "output"], "output archive", "file", "out.bin")
class JsCommandLineOption : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsCommandLineOption(const QString& name)
        : QObject(nullptr), m_opt(name) {}

    Q_INVOKABLE explicit JsCommandLineOption(const QStringList& names)
        : QObject(nullptr), m_opt(names) {}

    Q_INVOKABLE JsCommandLineOption(const QString& name, const QString& description)
        : QObject(nullptr), m_opt(name, description) {}

    Q_INVOKABLE JsCommandLineOption(const QStringList& names, const QString& description)
        : QObject(nullptr), m_opt(names, description) {}

    // Value-taking option: --output FILE (no default). Separate from the
    // 4-arg form because V4 does not dispatch via C++ default arguments
    // (CLAUDE.md quirk #15) — each arity needs its own overload.
    Q_INVOKABLE JsCommandLineOption(const QStringList& names, const QString& description,
                                    const QString& valueName)
        : QObject(nullptr), m_opt(names, description, valueName, QString()) {}

    Q_INVOKABLE JsCommandLineOption(const QStringList& names, const QString& description,
                                    const QString& valueName, const QString& defaultValue)
        : QObject(nullptr), m_opt(names, description, valueName, defaultValue) {}

    const QCommandLineOption& opt() const { return m_opt; }

private:
    QCommandLineOption m_opt;
};
