#include "qore-fs.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <filesystem>

namespace {

// Filters used everywhere: real entries only (drop "." / ".."), hidden
// included (dotfiles matter on embedded boxes — /etc, /proc, config dirs). System:
// devices, pipes, sockets and links that lead nowhere.
constexpr QDir::Filters kEntryFilters =
    QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot
    | QDir::CaseSensitive;

std::filesystem::path nativePath(const QString& path)
{
    return std::filesystem::path(QFile::encodeName(path).toStdString());
}

bool copyLink(const QString& from, const QString& to)
{
    std::error_code error;
    std::filesystem::copy_symlink(nativePath(from), nativePath(to), error);
    return !error;
}

bool copyEntries(const QString& src, const QString& dst)
{
    const QFileInfo from(src);
    if (!from.isReadable())
        return false;
    // For us alone while it fills: what is in it may be private too. A directory that was
    // there keeps its permissions.
    const bool created = !QFileInfo::exists(dst);
    if (created && !QDir().mkdir(dst, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return false;

    bool all = true;
    const QFileInfoList entries = QDir(src).entryInfoList(kEntryFilters, QDir::Name);
    for (const QFileInfo& entry : entries) {
        const QString path = entry.absoluteFilePath();
        const QString to = dst + QLatin1Char('/') + entry.fileName();
        if (entry.isSymLink())
            all &= copyLink(path, to);
        else if (entry.isDir())
            all &= copyEntries(path, to);
        else                                    // not a pipe: opening it waits
            all &= entry.isFile() && QFile::copy(path, to);
    }
    if (created)
        all &= QFile::setPermissions(dst, from.permissions());
    return all;
}

} // namespace

QStringList QoreFs::list(const QString& dir) const
{
    return list(dir, QStringList());
}

QStringList QoreFs::list(const QString& dir, const QStringList& filters) const
{
    QDir d(dir);
    if (!d.exists())
        return {};
    // entryList honours nameFilters; an empty filter list means "everything".
    return d.entryList(filters, kEntryFilters, QDir::Name);
}

QStringList QoreFs::walk(const QString& dir) const
{
    return walk(dir, QStringList());
}

QStringList QoreFs::walk(const QString& dir, const QStringList& filters) const
{
    QStringList out;
    if (!QFileInfo::exists(dir))
        return out;
    // Files only, recursing into real subdirectories (NOT symlinks — avoids
    // cyclic-tree loops). Hidden files included to match list().
    QDirIterator it(dir, filters, QDir::Files | QDir::Hidden | QDir::System | QDir::CaseSensitive,
                    QDirIterator::Subdirectories);
    while (it.hasNext())
        out.append(it.next());
    out.sort();
    return out;
}

QStringList QoreFs::glob(const QString& pattern) const
{
    // Split at the last "/" into a base directory and the wildcard name part.
    // No slash → match in the current directory.
    const int slash = pattern.lastIndexOf(QLatin1Char('/'));
    const QString base = slash < 0 ? QStringLiteral(".")
                       : slash == 0 ? QStringLiteral("/")
                                    : pattern.left(slash);
    const QString namePattern = pattern.mid(slash + 1);

    QDir d(base);
    if (!d.exists())
        return {};

    QStringList out;
    const QStringList names =
        d.entryList(QStringList{namePattern}, kEntryFilters, QDir::Name);
    out.reserve(names.size());
    for (const QString& n : names)
        out.append(d.filePath(n));
    return out;
}

bool QoreFs::copy(const QString& src, const QString& dst) const
{
    return QFile::copy(src, dst);
}

bool QoreFs::move(const QString& src, const QString& dst) const
{
    return QFile::rename(src, dst);
}

bool QoreFs::remove(const QString& path) const
{
    return QFile::remove(path);
}

bool QoreFs::removeTree(const QString& dir) const
{
    // For QDir an empty path (also an undefined in the script) is the working directory.
    if (dir.isEmpty())
        return false;
    // Without the slash at the end, which would follow a link. Emptying the directory a
    // link points to is not what removes the link.
    const QString path = QDir::cleanPath(dir);
    const QFileInfo info(path);
    if (info.isSymLink() || (info.exists() && !info.isDir()))
        return false;
    return QDir(path).removeRecursively();
}

bool QoreFs::copyTree(const QString& src, const QString& dst) const
{
    // For QDir an empty path is the working directory.
    if (src.isEmpty() || dst.isEmpty())
        return false;
    const QString from = QFileInfo(src).canonicalFilePath();
    if (!QFileInfo(from).isDir())
        return false;
    // Also through links, and before anything of `dst` is there.
    std::error_code error;
    const std::filesystem::path real =
        std::filesystem::weakly_canonical(nativePath(QFileInfo(dst).absoluteFilePath()), error);
    const QString to = QFile::decodeName(QByteArray::fromStdString(real.string()));
    if (error || to == from || to.startsWith(from == u"/" ? from : from + QLatin1Char('/')))
        return false;
    return QDir().mkpath(QFileInfo(to).path()) && copyEntries(from, to);
}

bool QoreFs::mkpath(const QString& dir) const
{
    return QDir().mkpath(dir);
}
