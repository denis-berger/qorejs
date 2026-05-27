#pragma once

#include "../tui_item.h"
#include <QStringList>

class TuiTextEdit : public TuiItem {
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(int cursorRow READ cursorRow NOTIFY cursorRowChanged)
    Q_PROPERTY(int cursorCol READ cursorCol NOTIFY cursorColChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiTextEdit(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);

    int  lineCount() const;
    int  cursorRow() const;
    int  cursorCol() const;

    bool readOnly() const;
    void setReadOnly(bool v);

    int  fg() const;
    void setFg(int v);
    int  bg() const;
    void setBg(int v);

    const QStringList& lines() const;

    bool acceptsTab() const override;

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    void keyEvent(int key, const QString& text) override;

signals:
    void textChanged();
    void lineCountChanged();
    void cursorRowChanged();
    void cursorColChanged();
    void readOnlyChanged();
    void fgChanged();
    void bgChanged();

private:
    void ensureCursorVisible();
    void emitCursorChanged();

    QStringList m_lines{QString()};
    int  m_cursorRow = 0;
    int  m_cursorCol = 0;
    int  m_scrollOffset = 0;
    bool m_readOnly = false;
    int  m_fg = -1;
    int  m_bg = -1;
};
