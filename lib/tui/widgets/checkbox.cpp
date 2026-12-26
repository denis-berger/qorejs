#include "checkbox.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

TuiCheckbox::TuiCheckbox(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
}

// -----------------------------------------------------------------------------

QString TuiCheckbox::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    lookChanged();
    emit textChanged();
}

// -----------------------------------------------------------------------------

bool TuiCheckbox::checked() const
{
    return m_checked;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setChecked(bool v)
{
    if (m_checked == v)
        return;
    m_checked = v;
    emit checkedChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiCheckbox::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiCheckbox::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

YGSize TuiCheckbox::measureLook(const tui::MeasureConstraint&)
{
    return {float(4 + tui::textWidth(m_text)), 1.0f};   // "[x] "
}

// -----------------------------------------------------------------------------

void TuiCheckbox::drawLook(TuiPainter* p)
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    const bool unicode = unicodeGlyphs();
    const QString preset = glyphPreset(tui::Glyph::Toggle);
    p->text(0, 0, m_checked ? tui::toggleOn(preset, unicode) : tui::toggleOff(preset, unicode),
            s.fg, s.bg, s.attrs);
    p->text(3, 0, QLatin1Char(' ') + m_text, s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

bool TuiCheckbox::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    if (key == tui::Enter || key == 0x20) {
        toggle();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiCheckbox::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    toggle();
}

// -----------------------------------------------------------------------------

void TuiCheckbox::toggle()
{
    m_checked = !m_checked;
    scheduleRender();
    emit checkedChanged();
    emit toggled();
}
