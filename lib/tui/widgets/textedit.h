#pragma once

#include "widget.h"
#include <QStringList>

// Lines of text to edit. They are not wrapped: it scrolls in both directions so that the
// cursor is seen.
class TuiTextEdit : public TuiWidget {
    Q_OBJECT
    QML_NAMED_ELEMENT(TextEdit)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    Q_PROPERTY(int cursorRow READ cursorRow NOTIFY cursorRowChanged)
    Q_PROPERTY(int cursorCol READ cursorCol NOTIFY cursorColChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY readOnlyChanged)
    Q_PROPERTY(bool overwriteMode READ overwriteMode WRITE setOverwriteMode NOTIFY overwriteModeChanged)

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

    Q_INVOKABLE QStringList lines() const;
    // The first line that is seen, the first cell of it, and the cell of the cursor in
    // its line.
    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }
    Q_INVOKABLE int scrollColumn() const { return m_scrollCol; }
    Q_INVOKABLE int cursorCell() const;

    // Tab is for the text. Not when that is only to read: then it leaves.
    bool acceptsTab() const override { return !m_readOnly && TuiItem::acceptsTab(); }

    void applyLayoutResults() override;
    bool keyEvent(const tui::KeyEvent& e) override;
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

protected:
    QString skinRoleName() const override { return QStringLiteral("TextEdit"); }
    void    drawLook(TuiPainter* p) override;
    YGSize  measureLook(const tui::MeasureConstraint& c) override;

private:
    int  textCells() const;
    void fitView();
    // `goal`: the cell that moving up and down stays at, -1 to forget it.
    void moveTo(int row, int col, int goal = -1);
    void moveRows(int rows);
    // The text is another one, with the cursor there now.
    void edited(int oldCount, int row, int col);
    void publishCursor();

    QStringList m_lines{QString()};
    int  m_cursorRow = 0;
    int  m_cursorCol = 0;
    int  m_shownRow = 0;        // what the last signals were about
    int  m_shownCol = 0;
    int  m_goalCell = -1;
    int  m_scrollOffset = 0;
    int  m_scrollCol = 0;
    bool m_readOnly = false;
    bool m_overwriteMode = false;
};
