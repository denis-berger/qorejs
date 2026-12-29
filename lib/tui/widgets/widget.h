#pragma once

#include "../tui-item.h"

// What the widgets with a text have in common: its color and that of the background, -1 for those of
// the theme.
class TuiWidget : public TuiItem {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    using TuiItem::TuiItem;

    int  fg() const { return m_fg; }
    void setFg(int v);
    int  bg() const { return m_bg; }
    void setBg(int v);

signals:
    void fgChanged();
    void bgChanged();

protected:
    int m_fg = -1;
    int m_bg = -1;
};
