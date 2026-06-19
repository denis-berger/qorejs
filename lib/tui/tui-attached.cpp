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
    return m_fillWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFillWidth(bool v)
{
    if (m_fillWidth == v)
        return;
    m_fillWidth = v;
    triggerLayout();
    emit fillWidthChanged();
}

// -----------------------------------------------------------------------------

bool TuiAttached::fillHeight() const
{
    return m_fillHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFillHeight(bool v)
{
    if (m_fillHeight == v)
        return;
    m_fillHeight = v;
    triggerLayout();
    emit fillHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::preferredWidth() const
{
    return m_preferredWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setPreferredWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_preferredWidth, 1.0f + v))
        return;
    m_preferredWidth = v;
    triggerLayout();
    emit preferredWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::preferredHeight() const
{
    return m_preferredHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setPreferredHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_preferredHeight, 1.0f + v))
        return;
    m_preferredHeight = v;
    triggerLayout();
    emit preferredHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::minimumWidth() const
{
    return m_minimumWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMinimumWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_minimumWidth, 1.0f + v))
        return;
    m_minimumWidth = v;
    triggerLayout();
    emit minimumWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::minimumHeight() const
{
    return m_minimumHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMinimumHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_minimumHeight, 1.0f + v))
        return;
    m_minimumHeight = v;
    triggerLayout();
    emit minimumHeightChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::maximumWidth() const
{
    return m_maximumWidth;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMaximumWidth(float v)
{
    if (qFuzzyCompare(1.0f + m_maximumWidth, 1.0f + v))
        return;
    m_maximumWidth = v;
    triggerLayout();
    emit maximumWidthChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::maximumHeight() const
{
    return m_maximumHeight;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMaximumHeight(float v)
{
    if (qFuzzyCompare(1.0f + m_maximumHeight, 1.0f + v))
        return;
    m_maximumHeight = v;
    triggerLayout();
    emit maximumHeightChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Align TuiAttached::alignSelf() const
{
    return m_alignSelf;
}

// -----------------------------------------------------------------------------

void TuiAttached::setAlignSelf(Align v)
{
    if (m_alignSelf == v)
        return;
    m_alignSelf = v;
    triggerLayout();
    emit alignSelfChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::flexGrow() const
{
    return m_flexGrow;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFlexGrow(float v)
{
    if (qFuzzyCompare(1.0f + m_flexGrow, 1.0f + v))
        return;
    m_flexGrow = v;
    triggerLayout();
    emit flexGrowChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::flexShrink() const
{
    return m_flexShrink;
}

// -----------------------------------------------------------------------------

void TuiAttached::setFlexShrink(float v)
{
    if (qFuzzyCompare(1.0f + m_flexShrink, 1.0f + v))
        return;
    m_flexShrink = v;
    triggerLayout();
    emit flexShrinkChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::margins() const
{
    return m_margins;
}

// -----------------------------------------------------------------------------

void TuiAttached::setMargins(float v)
{
    if (qFuzzyCompare(1.0f + m_margins, 1.0f + v))
        return;
    m_margins = v;
    triggerLayout();
    emit marginsChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::leftMargin() const
{
    return m_leftMargin;
}

// -----------------------------------------------------------------------------

void TuiAttached::setLeftMargin(float v)
{
    if (qFuzzyCompare(1.0f + m_leftMargin, 1.0f + v))
        return;
    m_leftMargin = v;
    triggerLayout();
    emit leftMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::topMargin() const
{
    return m_topMargin;
}

// -----------------------------------------------------------------------------

void TuiAttached::setTopMargin(float v)
{
    if (qFuzzyCompare(1.0f + m_topMargin, 1.0f + v))
        return;
    m_topMargin = v;
    triggerLayout();
    emit topMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::rightMargin() const
{
    return m_rightMargin;
}

// -----------------------------------------------------------------------------

void TuiAttached::setRightMargin(float v)
{
    if (qFuzzyCompare(1.0f + m_rightMargin, 1.0f + v))
        return;
    m_rightMargin = v;
    triggerLayout();
    emit rightMarginChanged();
}

// -----------------------------------------------------------------------------

float TuiAttached::bottomMargin() const
{
    return m_bottomMargin;
}

// -----------------------------------------------------------------------------

void TuiAttached::setBottomMargin(float v)
{
    if (qFuzzyCompare(1.0f + m_bottomMargin, 1.0f + v))
        return;
    m_bottomMargin = v;
    triggerLayout();
    emit bottomMarginChanged();
}
