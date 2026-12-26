#pragma once

#include <QSettings>

#include "js-args.h"

// JS-facing wrapper for QSettings. QSettings is already a QObject, so we
// subclass directly and re-expose the non-slot methods as Q_INVOKABLE.
// Constructors as Qt's: none, (organization[, application]), (fileName, format).
// Slots (setValue, remove, clear, sync) are inherited and callable from V4.
class JsSettings : public QSettings {
    Q_OBJECT

public:
    Q_INVOKABLE JsSettings() : QSettings() {}
    Q_INVOKABLE JsSettings(const QString& fileName, int format)
        : QSettings(fileName, QSettings::Format(format)) {}
    Q_INVOKABLE explicit JsSettings(const QString& organization) : QSettings(organization) {}
    Q_INVOKABLE JsSettings(const QString& organization, const QString& application)
        : QSettings(organization, application) {}

    // Re-expose QSettings slots explicitly — inherited slots are not always
    // visible through newQMetaObject() in V4.
    // Not a QVariant parameter: V4 puts an array or an object in there as a QJSValue,
    // which QSettings writes in a form nobody can read.
    Q_INVOKABLE void    setValue(const QString& key, const QJSValue& value) {
        if (value.isCallable())
            throwFor(this, QJSValue::TypeError, QStringLiteral("a function cannot be stored"));
        else if (const auto bytes = bytesOf(value))
            QSettings::setValue(key, *bytes);
        else
            QSettings::setValue(key, value.toVariant());
    }
    Q_INVOKABLE void    remove(const QString& key)                          { QSettings::remove(key); }
    Q_INVOKABLE void    clear()                                             { QSettings::clear(); }
    Q_INVOKABLE void    sync()                                              { QSettings::sync(); }

    Q_INVOKABLE QVariant value(const QString& key) const
        { return QSettings::value(key); }
    Q_INVOKABLE QVariant value(const QString& key, const QVariant& def) const
        { return QSettings::value(key, def); }

    Q_INVOKABLE bool    contains(const QString& key) const    { return QSettings::contains(key); }
    Q_INVOKABLE void    beginGroup(const QString& prefix)     { QSettings::beginGroup(prefix); }
    Q_INVOKABLE void    endGroup()                            { QSettings::endGroup(); }
    Q_INVOKABLE QString group() const                         { return QSettings::group(); }
    Q_INVOKABLE int     beginReadArray(const QString& prefix) { return QSettings::beginReadArray(prefix); }
    Q_INVOKABLE void    beginWriteArray(const QString& prefix){ QSettings::beginWriteArray(prefix); }
    Q_INVOKABLE void    beginWriteArray(const QString& prefix, int size) { QSettings::beginWriteArray(prefix, size); }
    Q_INVOKABLE void    endArray()                            { QSettings::endArray(); }
    Q_INVOKABLE void    setArrayIndex(int i)                  { QSettings::setArrayIndex(i); }
    Q_INVOKABLE QStringList allKeys() const                   { return QSettings::allKeys(); }
    Q_INVOKABLE QStringList childKeys() const                 { return QSettings::childKeys(); }
    Q_INVOKABLE QStringList childGroups() const               { return QSettings::childGroups(); }
    Q_INVOKABLE QString fileName() const                      { return QSettings::fileName(); }
    Q_INVOKABLE bool    isWritable() const                    { return QSettings::isWritable(); }
    Q_INVOKABLE int     status() const                        { return int(QSettings::status()); }
    Q_INVOKABLE QString applicationName() const               { return QSettings::applicationName(); }
    Q_INVOKABLE QString organizationName() const              { return QSettings::organizationName(); }

    // Format/Scope/Status are QSettings' own Q_ENUMs and reach JS through
    // inheritance (quirk #1) — no mirror needed. tests/test-qsettings.js
    // asserts they resolve.
};
