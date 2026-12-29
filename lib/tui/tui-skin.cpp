#include "tui-skin.h"

#include "js-hold.h"

// -----------------------------------------------------------------------------

void TuiSkin::setName(const QString& v)
{
    if (m_name == v)
        return;
    m_name = v;
    emit changed();
}

// -----------------------------------------------------------------------------

void TuiSkin::setBase(TuiSkin* v)
{
    if (m_base == v)
        return;
    m_base = v;
    m_baseHold = tui::holdForScript(this, v);
    emit changed();
}

// -----------------------------------------------------------------------------

// Not compared with the old ones: that is slow, and they are set once.
void TuiSkin::setComponents(const QVariantMap& v)
{
    m_components = v;
    m_entries.clear();
    for (auto it = v.cbegin(); it != v.cend(); ++it) {
        if (auto* c = qobject_cast<QQmlComponent*>(it->value<QObject*>()))
            m_entries.insert(it.key(), {c, tui::holdForScript(this, c)});
    }
    emit changed();
}

// -----------------------------------------------------------------------------

QQmlComponent* TuiSkin::resolve(const QString& name) const
{
    // Not without end: `base` may lead back here.
    int depth = 0;
    for (const TuiSkin* s = this; s && depth < 16; s = s->m_base, ++depth) {
        if (QQmlComponent* c = s->m_entries.value(name).component)
            return c;
    }
    return nullptr;
}
