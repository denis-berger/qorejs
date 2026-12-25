#include "memory-files.h"

#include <QByteArray>
#include <QJSValue>
#include <QList>
#include <QLocale>
#include <QMap>
#include <QQmlEngine>
#include <QResource>
#include <QStringList>
#include <QtEndian>

#include <algorithm>

namespace {

// -----------------------------------------------------------------------------
// Qt reads resources from the binary format `rcc --binary` writes; version 1 of
// it, which every Qt 6 accepts, is built here. All numbers are big-endian.
//
//   header   "qres", version, offsets of the tree, the data and the names
//   tree     14 bytes per node: name offset, flags, then for a directory the
//            count and index of its children, for a file territory, language
//            and data offset. Children lie together, sorted by name hash.
//   data     per file: length, bytes
//   names    per node: length, hash, UTF-16

struct Node {
    QString              name;
    bool                 isDir = true;
    QByteArray           data;
    QMap<QString, Node*> children;

    ~Node() { qDeleteAll(children); }
};

template <typename T> void put(QByteArray& out, T value)
{
    const T big = qToBigEndian(value);
    out.append(reinterpret_cast<const char*>(&big), sizeof big);
}

// Has to match qt_hash() in QtCore, which looks the names up by it.
quint32 nameHash(const QString& name)
{
    quint32 h = 0;
    for (const QChar c : name) {
        h = (h << 4) + c.unicode();
        h ^= (h & 0xf0000000) >> 23;
        h &= 0x0fffffff;
    }
    return h;
}

QByteArray buildResource(Node& root)
{
    QByteArray tree, data, names;
    QList<Node*> nodes { &root };          // in tree order; grows while walked
    for (qsizetype i = 0; i < nodes.size(); ++i) {
        Node* node = nodes.at(i);

        put(tree, quint32(names.size()));
        put(names, quint16(node->name.size()));
        put(names, nameHash(node->name));
        for (const QChar c : std::as_const(node->name))
            put(names, quint16(c.unicode()));

        if (node->isDir) {
            QList<Node*> children = node->children.values();
            std::sort(children.begin(), children.end(), [](Node* a, Node* b) {
                return nameHash(a->name) < nameHash(b->name);
            });
            put(tree, quint16(2));
            put(tree, quint32(children.size()));
            put(tree, quint32(nodes.size()));
            nodes << children;
        } else {
            put(tree, quint16(0));
            put(tree, quint16(QLocale::AnyTerritory));
            put(tree, quint16(QLocale::C));
            put(tree, quint32(data.size()));
            put(data, quint32(node->data.size()));
            data += node->data;
        }
    }

    constexpr quint32 headerSize = 20;
    QByteArray out("qres");
    put(out, quint32(1));
    put(out, headerSize);
    put(out, quint32(headerSize + tree.size()));
    put(out, quint32(headerSize + tree.size() + data.size()));
    return out + tree + data + names;
}

} // namespace

// -----------------------------------------------------------------------------

MemoryFiles::MemoryFiles(QQmlEngine& engine)
    : QObject(&engine), m_engine(engine)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
}

// -----------------------------------------------------------------------------

QString MemoryFiles::mount(const QVariantMap& files)
{
    Node root;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        Node* node = &root;
        const QStringList path = it.key().split(u'/');
        for (qsizetype i = 0; i < path.size(); ++i) {
            const QString& name = path.at(i);
            Node*& next = node->children[name];
            if (!next)
                next = new Node { name, i + 1 < path.size(), {}, {} };
            node = next;
            // An empty name, or a file that is also a directory.
            if (name.isEmpty() || name.startsWith(u'.') || node->isDir != (i + 1 < path.size())) {
                m_engine.throwError(QJSValue::TypeError,
                    QStringLiteral("mountFiles: bad file name '%1'").arg(it.key()));
                return {};
            }
        }
        node->data = it.value().toString().toUtf8();
    }

    // Qt keeps pointing at the data. It is never given back: engines, sessions
    // and the type cache may read from it at any time.
    static QList<QByteArray> s_mounted;
    s_mounted << buildResource(root);
    const QString prefix = QStringLiteral("/qore-memory/%1").arg(s_mounted.size());
    const auto* bytes = reinterpret_cast<const uchar*>(s_mounted.last().constData());
    if (!QResource::registerResource(bytes, prefix)) {
        m_engine.throwError(QStringLiteral("mountFiles: Qt refused the resource data"));
        return {};
    }
    return u':' + prefix;
}

// -----------------------------------------------------------------------------

void installMemoryFiles(QQmlEngine& engine)
{
    const QJSValue files = engine.newQObject(new MemoryFiles(engine));
    engine.globalObject().setProperty(QStringLiteral("__qoreMountFiles"),
        engine.evaluate(QStringLiteral(
            "(function(m){ return function(files){ return m.mount(files); }; })"))
            .call({ files }));
}
