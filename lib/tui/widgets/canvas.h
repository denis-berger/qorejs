#pragma once

#include "viewport.h"

class TuiCanvas : public TuiViewport {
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

signals:
    void fgChanged();
    void bgChanged();

private:
    int  m_fg = -1;
    int  m_bg = -1;
};
