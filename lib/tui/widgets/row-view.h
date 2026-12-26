#pragma once

#include "../tui-item.h"

// What List, SelectionList, Table and Tree have in common: rows below each other, one of
// them the current one, in a window that is scrolled to keep that one in view.
class TuiRowView : public TuiItem {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedFgChanged)
    Q_PROPERTY(int selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedBgChanged)

public:
    explicit TuiRowView(QObject* parent = nullptr);

    int  currentIndex() const { return m_currentIndex; }
    // For a script. What it asks for may come before the rows do: the engine sets plain
    // values first.
    void setCurrentIndex(int v);
    int  count() const { return rowCount(); }

    int  fg() const { return m_fg; }
    void setFg(int v);
    int  bg() const { return m_bg; }
    void setBg(int v);
    int  selectedFg() const { return m_selectedFg; }
    void setSelectedFg(int v);
    int  selectedBg() const { return m_selectedBg; }
    void setSelectedBg(int v);

    // The first row in view.
    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }
    // { fg, bg, attrs } of a row, for the look of a skin.
    Q_INVOKABLE QVariantMap rowStyle(int index) const;

    bool keyEvent(const tui::KeyEvent& e) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;
    void applyLayoutResults() override;

signals:
    void currentIndexChanged();
    void countChanged();
    void fgChanged();
    void bgChanged();
    void selectedFgChanged();
    void selectedBgChanged();

protected:
    virtual int  rowCount() const = 0;
    virtual int  headerRows() const { return 0; }
    // The cells the widest row takes.
    virtual int  rowWidth() const = 0;
    virtual void drawHeader(TuiPainter* p) { Q_UNUSED(p) }
    virtual void drawRow(TuiPainter* p, int line, int index, const tui::Style& style) = 0;
    // Enter, and a click on a row at a cell of it.
    virtual void rowEntered() = 0;
    virtual void rowPressed(int index, int col) { Q_UNUSED(col) moveTo(index); }
    // Tells that another row is the current one.
    virtual void emitCurrentChanged() { emit currentIndexChanged(); }

    void   drawLook(TuiPainter* p) override;
    YGSize measureLook(const tui::MeasureConstraint& c) override;

    tui::Style rowStyleOf(int index) const;
    // Make a row the current one, the nearest there is. For what the user does.
    void moveTo(int index);
    // The rows are others now: whether the index of the current one is, too.
    bool fitCurrentIndex();
    void fitWindow();

    int m_currentIndex = 0;

private:
    void       makeCurrent(int index);
    int        visibleRows() const { return lookRect().height() - headerRows(); }

    int m_wantedIndex = -1;     // asked for when there was no such row yet
    int m_scrollOffset = 0;
    int m_fg = -1;
    int m_bg = -1;
    int m_selectedFg = -1;
    int m_selectedBg = -1;
};
