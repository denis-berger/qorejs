#pragma once

#include <QSettings>

// JS-facing wrapper for QSettings. QSettings is already a QObject, so we
// subclass directly and re-expose the non-slot methods as Q_INVOKABLE.
// Constructors: 0-arg (default scope) or 2-arg (fileName + Format enum).
// Slots (setValue, remove, clear, sync) are inherited and callable from V4.
class JsSettings : public QSettings {
    Q_OBJECT

public:
    Q_INVOKABLE JsSettings() : QSettings() {}
    Q_INVOKABLE JsSettings(const QString& fileName, int format)
        : QSettings(fileName, QSettings::Format(format)) {}

    // Re-expose QSettings slots explicitly — inherited slots are not always
    // visible through newQMetaObject() in V4.
    Q_INVOKABLE void    setValue(const QString& key, const QVariant& value) { QSettings::setValue(key, value); }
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

    enum Format {
        NativeFormat  = QSettings::NativeFormat,
        IniFormat     = QSettings::IniFormat,
        InvalidFormat = QSettings::InvalidFormat,
    };
    Q_ENUM(Format)

    enum Scope {
        UserScope   = QSettings::UserScope,
        SystemScope = QSettings::SystemScope,
    };
    Q_ENUM(Scope)

    enum Status {
        NoError     = QSettings::NoError,
        AccessError = QSettings::AccessError,
        FormatError = QSettings::FormatError,
    };
    Q_ENUM(Status)
};
