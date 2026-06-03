#pragma once

#include "../tui_item.h"
#include "tui/render/cell_buffer.h"

class TuiCanvas : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Canvas)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiCanvas(QObject* parent = nullptr);

    int  fg() const;
    void setFg(int v);
    int  bg() const;
    void setBg(int v);

    Q_INVOKABLE void clear();
    Q_INVOKABLE void drawText(int col, int row, const QString& text,
                              int fg = -1, int bg = -1);
    Q_INVOKABLE void drawCell(int col, int row, int ch, int fg = -1, int bg = -1);

    bool clipsChildren() const override;
    void applyLayoutResults() override;
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void fgChanged();
    void bgChanged();

private:
    void paintSubTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier);

    int  m_fg = -1;
    int  m_bg = -1;
    tui::CellBuffer m_contentBuffer;
};
