#include "wui-viewport.h"
#include "wui-page.h"

#include <QtDebug>

WuiViewport::WuiViewport(QObject* parent) : QObject(parent)
{
    m_breakpoints = {
        QVariantMap{{"name", "narrow"}, {"media", "(max-width: 599px)"}},
        QVariantMap{{"name", "medium"}, {"media", "(max-width: 1023px)"}},
    };
}

WuiViewport::~WuiViewport()
{
    if (m_page && m_page->viewport() == this)
        m_page->setViewport(nullptr);
}

void WuiViewport::componentComplete()
{
    for (QObject* p = parent(); p; p = p->parent()) {
        if (auto* page = qobject_cast<WuiPage*>(p)) {
            m_page = page;
            break;
        }
    }
    if (!m_page) {
        qWarning("Wui: a Viewport must be inside a Page");
        return;
    }
    if (m_page->viewport()) {
        qWarning("Wui: a Page has one Viewport — this one is ignored");
        return;
    }
    m_page->setViewport(this);
}

void WuiViewport::setBreakpoints(const QVariantList& b)
{
    const QString before = breakpoint();
    m_breakpoints = b;
    m_index = -1;              // the browser re-evaluates and reports
    emit breakpointsChanged();
    if (breakpoint() != before)
        emit breakpointChanged();
    if (m_page)
        m_page->mediaChanged();
}

void WuiViewport::setFallback(const QString& f)
{
    if (m_fallback == f)
        return;
    const QString before = breakpoint();
    m_fallback = f;
    emit fallbackChanged();
    if (breakpoint() != before)
        emit breakpointChanged();
}

QString WuiViewport::breakpoint() const
{
    if (m_index < 0 || m_index >= m_breakpoints.size())
        return m_fallback;
    return m_breakpoints.at(m_index).toMap().value("name").toString();
}

QStringList WuiViewport::media() const
{
    QStringList out;
    for (const QVariant& b : m_breakpoints)
        out << b.toMap().value("media").toString();
    return out;
}

void WuiViewport::applyIndex(int index)
{
    const QString before = breakpoint();
    m_index = index;
    if (breakpoint() != before)
        emit breakpointChanged();
}
