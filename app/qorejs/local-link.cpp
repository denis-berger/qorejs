#include "local-link.h"

#include <QJSValue>
#include <QMetaObject>
#include <QQmlEngine>

#include <utility>

LocalLink* LocalLink::makePair(QObject* owner)
{
    auto* near = new LocalLink(owner);
    auto* far  = new LocalLink(owner);
    near->m_far = far;
    far->m_far  = near;
    QQmlEngine::setObjectOwnership(near, QQmlEngine::CppOwnership);
    QQmlEngine::setObjectOwnership(far, QQmlEngine::CppOwnership);
    return near;
}

QStringList LocalLink::open()
{
    if (!m_far)
        return {};
    m_opening = true;
    emit m_far->opened();
    m_opening = false;
    return std::exchange(m_early, {});
}

void LocalLink::send(const QString& text)
{
    if (!m_far)
        return;
    if (m_far->m_opening) {
        m_far->m_early << text;
        return;
    }
    QMetaObject::invokeMethod(m_far, [far = m_far.data(), text] { emit far->message(text); },
                              Qt::QueuedConnection);
}

void LocalLink::close(int code, const QString& reason)
{
    Q_UNUSED(code);
    Q_UNUSED(reason);
    if (m_far)
        m_far->deleteLater();
    deleteLater();
}

// -----------------------------------------------------------------------------

// Makes the links, for one host engine.
class LocalLinks : public QObject {
    Q_OBJECT
public:
    explicit LocalLinks(QQmlEngine& engine) : QObject(&engine)
    {
        QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    }
    Q_INVOKABLE QObject* make() { return LocalLink::makePair(this); }
};

void installLocalLink(QQmlEngine& engine)
{
    const QJSValue links = engine.newQObject(new LocalLinks(engine));
    engine.globalObject().setProperty(QStringLiteral("__qoreLocalLink"),
        engine.evaluate(QStringLiteral(
            "(function(l){ return function(){ return l.make(); }; })"))
            .call({ links }));
}

#include "local-link.moc"
