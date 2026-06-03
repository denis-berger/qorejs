#pragma once

#include "../tui_item.h"

class TuiButton : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Button)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiButton(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;

signals:
    void textChanged();
    void fgChanged();
    void bgChanged();
    void clicked();

private:
    QString m_text;
    int     m_fg = -1;
    int     m_bg = -1;
};
