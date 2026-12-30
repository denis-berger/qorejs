#pragma once

#include <QCommandLineOption>
#include <QObject>
#include <QString>
#include <QStringList>

// QCommandLineOption, a value type. addOption() takes what it needs with opt().
//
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

    // With a value and no default: --output FILE. V4 does not see C++ default arguments here, so
    // that each number of arguments has a constructor.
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
