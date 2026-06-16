#pragma once

#include "../tui_item.h"
#include <QStringList>

class TuiTextEditAppearance;  // C++ default appearance (defined in textedit.cpp)

// Model-B canonical host for TextEdit.
class TuiTextEdit : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(TextEdit)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(int cursorRow READ cursorRow NOTIFY cursorRowChanged)
    Q_PROPERTY(int cursorCol READ cursorCol NOTIFY cursorColChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool overwriteMode READ overwriteMode WRITE setOverwriteMode NOTIFY overwriteModeChanged)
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

    bool overwriteMode() const;
    void setOverwriteMode(bool v);

    int  fg() const;
    void setFg(int v);
    int  bg() const;
    void setBg(int v);

    Q_INVOKABLE QStringList lines() const;
    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }

    bool acceptsTab() const override;

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;
    bool cursorInfo(int& col, int& row, int& shapeCode) const override;

signals:
    void textChanged();
    void lineCountChanged();
    void cursorRowChanged();
    void cursorColChanged();
    void readOnlyChanged();
    void overwriteModeChanged();
    void fgChanged();
    void bgChanged();

protected:
    QString  skinRoleName() const override { return QStringLiteral("TextEdit"); }
    TuiItem* createDefaultAppearance() override;

private:
    void ensureCursorVisible();
    void emitCursorChanged();

    QStringList m_lines{QString()};
    int  m_cursorRow = 0;
    int  m_cursorCol = 0;
    int  m_scrollOffset = 0;
    bool m_readOnly = false;
    bool m_overwriteMode = false;
    int  m_fg = -1;
    int  m_bg = -1;
};
