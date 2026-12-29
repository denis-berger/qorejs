#include "abstract-button.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

// -----------------------------------------------------------------------------

TuiAbstractButton::TuiAbstractButton(QObject* parent)
    : TuiWidget(parent)
{
    useLookMeasure();
}

// -----------------------------------------------------------------------------

void TuiAbstractButton::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    lookChanged();
    emit textChanged();
}

// -----------------------------------------------------------------------------

YGSize TuiAbstractButton::measureLook(const tui::MeasureConstraint&)
{
    return {float(4 + tui::textWidth(m_text)), 1.0f};
}

// -----------------------------------------------------------------------------

bool TuiAbstractButton::keyEvent(const tui::KeyEvent& e)
{
    if (e.key == tui::Enter || e.key == 0x20) {
        activate();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiAbstractButton::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    activate();
}
