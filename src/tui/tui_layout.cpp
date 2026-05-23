#include "tui_layout.h"

// --- TuiHbox ---

TuiHbox::TuiHbox(QObject* parent) : TuiItem(parent) {
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionRow);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

float TuiHbox::spacing() const { return m_spacing; }
void TuiHbox::setSpacing(float v) {
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v)) return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

int TuiHbox::justifyContent() const { return m_justifyContent; }
void TuiHbox::setJustifyContent(int v) {
    if (m_justifyContent == v) return;
    m_justifyContent = v;
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(v));
    scheduleLayout();
    emit justifyContentChanged();
}

int TuiHbox::alignItems() const { return m_alignItems; }
void TuiHbox::setAlignItems(int v) {
    if (m_alignItems == v) return;
    m_alignItems = v;
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(v));
    scheduleLayout();
    emit alignItemsChanged();
}

float TuiHbox::padding() const { return m_padding; }
void TuiHbox::setPadding(float v) {
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v)) return;
    m_padding = v;
    YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, v);
    scheduleLayout();
    emit paddingChanged();
}

void TuiHbox::componentComplete() {
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(m_alignItems));
    if (m_padding > 0)
        YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, m_padding);
}

// --- TuiVbox ---

TuiVbox::TuiVbox(QObject* parent) : TuiItem(parent) {
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionColumn);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

float TuiVbox::spacing() const { return m_spacing; }
void TuiVbox::setSpacing(float v) {
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v)) return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

int TuiVbox::justifyContent() const { return m_justifyContent; }
void TuiVbox::setJustifyContent(int v) {
    if (m_justifyContent == v) return;
    m_justifyContent = v;
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(v));
    scheduleLayout();
    emit justifyContentChanged();
}

int TuiVbox::alignItems() const { return m_alignItems; }
void TuiVbox::setAlignItems(int v) {
    if (m_alignItems == v) return;
    m_alignItems = v;
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(v));
    scheduleLayout();
    emit alignItemsChanged();
}

float TuiVbox::padding() const { return m_padding; }
void TuiVbox::setPadding(float v) {
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v)) return;
    m_padding = v;
    YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, v);
    scheduleLayout();
    emit paddingChanged();
}

void TuiVbox::componentComplete() {
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(m_alignItems));
    if (m_padding > 0)
        YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, m_padding);
}
