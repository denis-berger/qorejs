#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

// `Fs`: lists of files, and what takes more than one call of QFile or QDir. Nothing throws: a list is
// empty and a bool false when it does not work.
//
// Hidden files are in the lists, and so are devices, pipes, sockets and links that lead nowhere: do not
// open all that walk() finds, a pipe waits for its other end. Patterns are case-sensitive, as the file
// system.
class QoreFs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Fs)
    QML_SINGLETON

public:
    explicit QoreFs(QObject* parent = nullptr) : QObject(parent) {}

    // The names in one directory, files and directories. `filters`: ["*.conf", "*.cfg"].
    Q_INVOKABLE QStringList list(const QString& dir) const;
    Q_INVOKABLE QStringList list(const QString& dir, const QStringList& filters) const;

    // The paths of all below that is no directory, sorted. Links to directories are not followed.
    Q_INVOKABLE QStringList walk(const QString& dir) const;
    Q_INVOKABLE QStringList walk(const QString& dir, const QStringList& filters) const;

    // The paths that match in one directory: wildcards (`*`, `?`, `[...]`) count after the last "/".
    Q_INVOKABLE QStringList glob(const QString& pattern) const;

    Q_INVOKABLE bool copy(const QString& src, const QString& dst) const;       // a single file
    Q_INVOKABLE bool move(const QString& src, const QString& dst) const;       // a file or a directory
    Q_INVOKABLE bool remove(const QString& path) const;                        // a single file
    // False, and nothing removed, for an empty path, a file and a link to a directory. True for what is
    // not there.
    Q_INVOKABLE bool removeTree(const QString& dir) const;
    // Links are copied as links, new directories get the permissions of theirs. False, and nothing
    // copied, for a copy into the tree itself. False too if something was not copied (a device, a pipe,
    // a file that is there already), the rest is there then.
    Q_INVOKABLE bool copyTree(const QString& src, const QString& dst) const;
    Q_INVOKABLE bool mkpath(const QString& dir) const;
};
