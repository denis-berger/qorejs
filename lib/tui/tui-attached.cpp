#include "tui-attached.h"

#include "tui-item.h"

// -----------------------------------------------------------------------------

TuiAttached::TuiAttached(QObject* parent)
    : QObject(parent) {}

// -----------------------------------------------------------------------------

TuiAttached* TuiAttached::qmlAttachedProperties(QObject* object)
{
    return new TuiAttached(object);
}

// -----------------------------------------------------------------------------

void TuiAttached::triggerLayout()
{
    if (auto* item = qobject_cast<TuiItem*>(parent()))
        item->scheduleLayout();
}

// -----------------------------------------------------------------------------

bool TuiAttached::fillWidth() const
{
    return m_hints.fillWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFillWidth(bool v)
{
    if (m_hints.fillWidth == v)
        return;
    m_hints.fillWidth = v;
    triggerLayout();
    emit fillWidthChanged();
}

// -----------------------------------------------------------------------------

bool TuiAttached::fillHeight() const
{
    return m_hints.fillHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFillHeight(bool v)
{
    if (m_hints.fillHeight == v)
        return;
    m_hints.fillHeight = v;
    triggerLayout();
    emit fillHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::preferredWidth() const
{
    return m_hints.preferredWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setPreferredWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.preferredWidth, 1.0f + v))
        return;
    m_hints.preferredWidth = v;
    triggerLayout();
    emit preferredWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::preferredHeight() const
{
    return m_hints.preferredHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setPreferredHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.preferredHeight, 1.0f + v))
        return;
    m_hints.preferredHeight = v;
    triggerLayout();
    emit preferredHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::minimumWidth() const
{
    return m_hints.minimumWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMinimumWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.minimumWidth, 1.0f + v))
        return;
    m_hints.minimumWidth = v;
    triggerLayout();
    emit minimumWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::minimumHeight() const
{
    return m_hints.minimumHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMinimumHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.minimumHeight, 1.0f + v))
        return;
    m_hints.minimumHeight = v;
    triggerLayout();
    emit minimumHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::maximumWidth() const
{
    return m_hints.maximumWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMaximumWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.maximumWidth, 1.0f + v))
        return;
    m_hints.maximumWidth = v;
    triggerLayout();
    emit maximumWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::maximumHeight() const
{
    return m_hints.maximumHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMaximumHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.maximumHeight, 1.0f + v))
        return;
    m_hints.maximumHeight = v;
    triggerLayout();
    emit maximumHeightChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Align TuiAttached::alignSelf() const
{
    return static_cast<Align>(m_hints.alignSelf);
}

// -----------------------------------------------------------------------------

void TuiAttached::setAlignSelf(Align v)
{
    if (m_hints.alignSelf == v)
        return;
    m_hints.alignSelf = v;
    triggerLayout();
    emit alignSelfChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::flexGrow() const
{
    return m_hints.flexGrow;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFlexGrow(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.flexGrow, 1.0f + v))
        return;
    m_hints.flexGrow = v;
    triggerLayout();
    emit flexGrowChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::flexShrink() const
{
    return m_hints.flexShrink;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFlexShrink(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.flexShrink, 1.0f + v))
        return;
    m_hints.flexShrink = v;
    triggerLayout();
    emit flexShrinkChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::margins() const
{
    return m_hints.margins;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMargins(float v)
{
    if (qFuzzyCompare(1.0f + m_hints.margins, 1.0f + v))
        return;
    m_hints.margins = v;
    triggerLayout();
    emit marginsChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::leftMargin() const
{
    return m_hints.leftMargin.value_or(0);
}

// -----------------------------------------------------------------------------

void TuiAttached::setLeftMargin(float v)
{
    if (m_hints.leftMargin && qFuzzyCompare(1.0f + *m_hints.leftMargin, 1.0f + v))
        return;
    m_hints.leftMargin = v;
    triggerLayout();
    emit leftMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::topMargin() const
{
    return m_hints.topMargin.value_or(0);
}

// -----------------------------------------------------------------------------

void TuiAttached::setTopMargin(float v)
{
    if (m_hints.topMargin && qFuzzyCompare(1.0f + *m_hints.topMargin, 1.0f + v))
        return;
    m_hints.topMargin = v;
    triggerLayout();
    emit topMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::rightMargin() const
{
    return m_hints.rightMargin.value_or(0);
}

// -----------------------------------------------------------------------------

void TuiAttached::setRightMargin(float v)
{
    if (m_hints.rightMargin && qFuzzyCompare(1.0f + *m_hints.rightMargin, 1.0f + v))
        return;
    m_hints.rightMargin = v;
    triggerLayout();
    emit rightMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::bottomMargin() const
{
    return m_hints.bottomMargin.value_or(0);
}

// -----------------------------------------------------------------------------

void TuiAttached::setBottomMargin(float v)
{
    if (m_hints.bottomMargin && qFuzzyCompare(1.0f + *m_hints.bottomMargin, 1.0f + v))
        return;
    m_hints.bottomMargin = v;
    triggerLayout();
    emit bottomMarginChanged();
}
