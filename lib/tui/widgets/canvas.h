#pragma once

#include "viewport.h"

// A viewport with a drawing behind its children. The drawing is the script's: it stays
// when the size changes, also what is beside the canvas for a while.
class TuiCanvas : public TuiViewport {
    Q_OBJECT
    QML_NAMED_ELEMENT(Canvas)

    // For what is drawn without a color, and for what is not drawn at all.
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
    // The character is its number, or a text with it.
    Q_INVOKABLE void drawCell(int col, int row, const QJSValue& ch, int fg = -1, int bg = -1);

signals:
    void fgChanged();
    void bgChanged();

protected:
    void paintBackground(tui::CellBuffer& buf) override;

private:
    tui::CellBuffer m_drawing;
    int  m_fg = -1;
    int  m_bg = -1;
};
