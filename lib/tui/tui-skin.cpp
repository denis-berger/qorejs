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

// No early-return guard: QVariantMap deep comparison is expensive, and
// components are typically assigned once at init (same idiom as TuiTheme).
void TuiSkin::setComponents(const QVariantMap& v)
{
    m_components = v;
    m_entries.clear();
    for (auto it = v.cbegin(); it != v.cend(); ++it) {
        // An inline `Component {}` arrives as a QObject* inside the QVariant.
        if (auto* c = qobject_cast<QQmlComponent*>(it->value<QObject*>()))
            m_entries.insert(it.key(), {c, tui::holdForScript(this, c)});
    }
    emit changed();
}

// -----------------------------------------------------------------------------

QQmlComponent* TuiSkin::resolve(const QString& name) const
{
    // Walk the base chain; a depth cap defends against a cyclic `base:`.
    int depth = 0;
    for (const TuiSkin* s = this; s && depth < 16; s = s->m_base, ++depth) {
        if (QQmlComponent* c = s->m_entries.value(name).component)
            return c;
    }
    return nullptr;
}
