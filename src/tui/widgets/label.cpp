#include "label.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/ansi_emitter.h"

TuiLabel::TuiLabel(QObject* parent) : TuiItem(parent) {}

QString TuiLabel::text() const { return m_text; }
void TuiLabel::setText(const QString& v) {
    if (m_text == v) return;
    m_text = v;
    emit textChanged();
    scheduleRender();
}

int TuiLabel::fg() const { return m_fg; }
void TuiLabel::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiLabel::bg() const { return m_bg; }
void TuiLabel::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

void TuiLabel::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || m_text.isEmpty()) return;
    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;
    buf.putString(x(), y(), m_text, fg, bg, 0);
}
