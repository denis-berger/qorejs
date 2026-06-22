#include "qore-fs.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

namespace {

// Filters used everywhere: real entries only (drop "." / ".."), hidden
// included (dotfiles matter on embedded boxes — /etc, /proc, config dirs).
constexpr QDir::Filters kEntryFilters =
    QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot;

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
    QDirIterator it(dir, filters, QDir::Files | QDir::Hidden,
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
