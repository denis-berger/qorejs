#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

// `Fs` — host-portable directory enumeration. Replaces Python `glob.glob` /
// `os.walk` / `os.listdir` and Node `fs.readdir({recursive})`. The existing
// QFile/QDir bindings cover single-file ops; the missing piece is recursive
// walking (QDirIterator::Subdirectories), so this singleton fills it.
//
// All three return a materialized JS array (paths are read eagerly, never a
// stateful C++ iterator across the V4 boundary). A nonexistent or unreadable
// directory yields an empty array, not an error. Hidden entries (dotfiles) are
// INCLUDED everywhere — "list everything, you filter" — which differs from
// Python glob, where `*` skips leading dots. So are devices, pipes, sockets and links
// that lead nowhere: do not open all that walk() finds, a pipe waits for its other end.
// Patterns are case-sensitive, as the file system. Symlinked subdirectories are NOT
// followed during walk(), so cyclic trees can't loop. Pure QtCore.
class QoreFs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Fs)
    QML_SINGLETON

public:
    explicit QoreFs(QObject* parent = nullptr) : QObject(parent) {}

    // Single-level listing (os.listdir / fs.readdir). Returns entry NAMES
    // (files + subdirs), excluding "." / "..". Optional glob-style name filters
    // (e.g. ["*.conf", "*.cfg"]) restrict the result; filters apply to files
    // and dirs alike.
    Q_INVOKABLE QStringList list(const QString& dir) const;
    Q_INVOKABLE QStringList list(const QString& dir, const QStringList& filters) const;

    // Recursive walk (os.walk flattened / fs.readdir {recursive:true}). Returns
    // full PATHS of every FILE under `dir` (directories themselves are not
    // emitted). Optional name filters restrict which files match.
    Q_INVOKABLE QStringList walk(const QString& dir) const;
    Q_INVOKABLE QStringList walk(const QString& dir, const QStringList& filters) const;

    // glob.glob — wildcard path matching over a single directory level. Splits
    // `pattern` at the last "/" into a base dir and a name pattern (`*`, `?`,
    // `[...]`), then returns matching full PATHS. Use walk() for recursion.
    Q_INVOKABLE QStringList glob(const QString& pattern) const;

    // High-level file ops (shutil / os.makedirs). All return a bool success and
    // never throw — false on failure, matching the "missing dir yields [], not
    // error" philosophy above. Scripts that want detail use the QFile/QDir
    // bindings directly.
    Q_INVOKABLE bool copy(const QString& src, const QString& dst) const;       // QFile::copy (single file)
    Q_INVOKABLE bool move(const QString& src, const QString& dst) const;       // QFile::rename (file or dir)
    Q_INVOKABLE bool remove(const QString& path) const;                        // QFile::remove (single file)
    // shutil.rmtree. False, and nothing removed, for an empty path, a file and a link to a
    // directory; true for what is not there.
    Q_INVOKABLE bool removeTree(const QString& dir) const;
    // shutil.copytree. Links are copied as links; new directories get the permissions of
    // theirs. False, and nothing copied, for a copy into the tree itself. False too if
    // something could not be copied (a device, a pipe, a file that is there already): the
    // rest is there then.
    Q_INVOKABLE bool copyTree(const QString& src, const QString& dst) const;
    Q_INVOKABLE bool mkpath(const QString& dir) const;                         // os.makedirs
};
