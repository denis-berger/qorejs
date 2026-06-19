#pragma once

#include <QObject>
#include <QStandardPaths>
#include <QStringList>

// Thin QObject wrapper around QStandardPaths' pure-static methods so they
// can be registered as a singleton (QStandardPaths.writableLocation(...)).
// Enums are mirrored here; register-all.cpp copies them onto the singleton
// object after construction because newQObject() doesn't surface Q_ENUMs
// automatically the way newQMetaObject() does.
class JsStandardPaths : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsStandardPaths(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString     writableLocation(int type) const
        { return QStandardPaths::writableLocation(QStandardPaths::StandardLocation(type)); }
    Q_INVOKABLE QStringList standardLocations(int type) const
        { return QStandardPaths::standardLocations(QStandardPaths::StandardLocation(type)); }
    Q_INVOKABLE QString     displayName(int type) const
        { return QStandardPaths::displayName(QStandardPaths::StandardLocation(type)); }
    Q_INVOKABLE QString     findExecutable(const QString& name) const
        { return QStandardPaths::findExecutable(name); }
    Q_INVOKABLE QString     findExecutable(const QString& name, const QStringList& paths) const
        { return QStandardPaths::findExecutable(name, paths); }
    Q_INVOKABLE QString     locate(int type, const QString& fileName) const
        { return QStandardPaths::locate(QStandardPaths::StandardLocation(type), fileName); }
    Q_INVOKABLE QString     locate(int type, const QString& fileName, int options) const
        { return QStandardPaths::locate(QStandardPaths::StandardLocation(type), fileName, QStandardPaths::LocateOptions(options)); }
    Q_INVOKABLE QStringList locateAll(int type, const QString& fileName) const
        { return QStandardPaths::locateAll(QStandardPaths::StandardLocation(type), fileName); }
    Q_INVOKABLE QStringList locateAll(int type, const QString& fileName, int options) const
        { return QStandardPaths::locateAll(QStandardPaths::StandardLocation(type), fileName, QStandardPaths::LocateOptions(options)); }

    enum StandardLocation {
        DesktopLocation      = QStandardPaths::DesktopLocation,
        DocumentsLocation    = QStandardPaths::DocumentsLocation,
        FontsLocation        = QStandardPaths::FontsLocation,
        ApplicationsLocation = QStandardPaths::ApplicationsLocation,
        MusicLocation        = QStandardPaths::MusicLocation,
        MoviesLocation       = QStandardPaths::MoviesLocation,
        PicturesLocation     = QStandardPaths::PicturesLocation,
        TempLocation         = QStandardPaths::TempLocation,
        HomeLocation         = QStandardPaths::HomeLocation,
        AppLocalDataLocation = QStandardPaths::AppLocalDataLocation,
        CacheLocation        = QStandardPaths::CacheLocation,
        GenericDataLocation  = QStandardPaths::GenericDataLocation,
        RuntimeLocation      = QStandardPaths::RuntimeLocation,
        ConfigLocation       = QStandardPaths::ConfigLocation,
        DownloadLocation     = QStandardPaths::DownloadLocation,
        GenericCacheLocation = QStandardPaths::GenericCacheLocation,
        GenericConfigLocation= QStandardPaths::GenericConfigLocation,
        AppDataLocation      = QStandardPaths::AppDataLocation,
        AppConfigLocation    = QStandardPaths::AppConfigLocation,
        PublicShareLocation  = QStandardPaths::PublicShareLocation,
        TemplatesLocation    = QStandardPaths::TemplatesLocation,
    };
    Q_ENUM(StandardLocation)

    enum LocateOption {
        LocateFile      = QStandardPaths::LocateFile,
        LocateDirectory = QStandardPaths::LocateDirectory,
    };
    Q_ENUM(LocateOption)
};
