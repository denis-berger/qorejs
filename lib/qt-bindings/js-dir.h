#pragma once

#include <QDir>
#include <QObject>
#include <QString>
#include <QStringList>

// JS-facing wrapper for QDir. QDir is a value type (no QObject base), so
// this wrapper holds a QDir member and forwards all calls. Enums are
// mirrored here so they surface through newQMetaObject().
class JsDir : public QObject {
    Q_OBJECT

public:
    enum Filter {
        Dirs           = QDir::Dirs,
        Files          = QDir::Files,
        Drives         = QDir::Drives,
        NoSymLinks     = QDir::NoSymLinks,
        AllEntries     = QDir::AllEntries,
        TypeMask       = QDir::TypeMask,
        Readable       = QDir::Readable,
        Writable       = QDir::Writable,
        Executable     = QDir::Executable,
        PermissionMask = QDir::PermissionMask,
        Modified       = QDir::Modified,
        Hidden         = QDir::Hidden,
        System         = QDir::System,
        AccessMask     = QDir::AccessMask,
        AllDirs        = QDir::AllDirs,
        CaseSensitive  = QDir::CaseSensitive,
        NoDot          = QDir::NoDot,
        NoDotDot       = QDir::NoDotDot,
        NoDotAndDotDot = QDir::NoDotAndDotDot,
        NoFilter       = QDir::NoFilter,
    };
    Q_ENUM(Filter)

    enum SortFlag {
        Name        = QDir::Name,
        Time        = QDir::Time,
        Size        = QDir::Size,
        Unsorted    = QDir::Unsorted,
        DirsFirst   = QDir::DirsFirst,
        Reversed    = QDir::Reversed,
        IgnoreCase  = QDir::IgnoreCase,
        DirsLast    = QDir::DirsLast,
        LocaleAware = QDir::LocaleAware,
        Type        = QDir::Type,
        NoSort      = QDir::NoSort,
    };
    Q_ENUM(SortFlag)

    Q_INVOKABLE JsDir() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsDir(const QString& path) : QObject(nullptr), m_dir(path) {}

    Q_INVOKABLE QString path() const                          { return m_dir.path(); }
    Q_INVOKABLE void    setPath(const QString& p)             { m_dir.setPath(p); }
    Q_INVOKABLE QString absolutePath() const                  { return m_dir.absolutePath(); }
    Q_INVOKABLE QString canonicalPath() const                 { return m_dir.canonicalPath(); }
    Q_INVOKABLE QString dirName() const                       { return m_dir.dirName(); }
    Q_INVOKABLE QString filePath(const QString& name) const   { return m_dir.filePath(name); }
    Q_INVOKABLE QString absoluteFilePath(const QString& name) const { return m_dir.absoluteFilePath(name); }

    Q_INVOKABLE bool exists() const                           { return m_dir.exists(); }
    Q_INVOKABLE bool hasEntry(const QString& name) const      { return m_dir.exists(name); }

    Q_INVOKABLE bool mkdir(const QString& name) const             { return m_dir.mkdir(name); }
    Q_INVOKABLE bool removeRecursively()                          { return m_dir.removeRecursively(); }
    Q_INVOKABLE bool mkpath(const QString& p) const           { return m_dir.mkpath(p); }
    Q_INVOKABLE bool rmdir(const QString& name) const         { return m_dir.rmdir(name); }
    Q_INVOKABLE bool rmpath(const QString& p) const           { return m_dir.rmpath(p); }
    Q_INVOKABLE bool remove(const QString& name)              { return m_dir.remove(name); }
    Q_INVOKABLE bool rename(const QString& from, const QString& to) { return m_dir.rename(from, to); }

    Q_INVOKABLE bool cd(const QString& dirName)               { return m_dir.cd(dirName); }
    Q_INVOKABLE bool cdUp()                                   { return m_dir.cdUp(); }

    Q_INVOKABLE QStringList entryList(int filters = QDir::NoFilter, int sort = QDir::NoSort) const {
        return m_dir.entryList(QDir::Filters(filters), QDir::SortFlags(sort));
    }
    Q_INVOKABLE QStringList entryList(const QStringList& nameFilters, int filters = QDir::NoFilter, int sort = QDir::NoSort) const {
        return m_dir.entryList(nameFilters, QDir::Filters(filters), QDir::SortFlags(sort));
    }

    Q_INVOKABLE uint count() const      { return m_dir.count(); }
    Q_INVOKABLE bool isEmpty() const    { return m_dir.isEmpty(); }
    Q_INVOKABLE bool isReadable() const { return m_dir.isReadable(); }
    Q_INVOKABLE bool isAbsolute() const { return m_dir.isAbsolute(); }
    Q_INVOKABLE bool isRelative() const { return m_dir.isRelative(); }
    Q_INVOKABLE bool makeAbsolute()     { return m_dir.makeAbsolute(); }

private:
    QDir m_dir;
};
