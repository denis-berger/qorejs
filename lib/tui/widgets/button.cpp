#include "button.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

TuiButton::TuiButton(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
}

// -----------------------------------------------------------------------------

QString TuiButton::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiButton::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    lookChanged();
    emit textChanged();
}

// -----------------------------------------------------------------------------

int TuiButton::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiButton::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiButton::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiButton::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

YGSize TuiButton::measureLook(const tui::MeasureConstraint&)
{
    return {float(4 + tui::textWidth(m_text)), 1.0f};   // "[ " and " ]"
}

// -----------------------------------------------------------------------------

void TuiButton::drawLook(TuiPainter* p)
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    const QString preset = glyphPreset(tui::Glyph::Button);
    const bool unicode = unicodeGlyphs();
    p->text(0, 0, tui::buttonOpen(preset, unicode) + QLatin1Char(' ') + m_text + QLatin1Char(' ')
                      + tui::buttonClose(preset, unicode),
            s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

bool TuiButton::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    if (key == tui::Enter || key == 0x20) {
        emit clicked();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiButton::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    emit clicked();
}
