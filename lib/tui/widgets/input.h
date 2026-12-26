#pragma once

#include "../tui-item.h"

class TuiInputAppearance;  // C++ default appearance (defined in input.cpp)

// Model-B canonical host for Input.  Fast path (no skin, no children): inline
// paint with fixed Yoga dims, zero overhead.  Delegate path: internal
// appearance child fills the host's space via flexGrow.
class TuiInput : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Input)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QString placeholderText READ placeholderText WRITE setPlaceholderText NOTIFY placeholderTextChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int maximumLength READ maximumLength WRITE setMaximumLength NOTIFY maximumLengthChanged)
    Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
    Q_PROPERTY(bool overwriteMode READ overwriteMode WRITE setOverwriteMode NOTIFY overwriteModeChanged)

public:
    explicit TuiInput(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    QString placeholderText() const;
    void    setPlaceholderText(const QString& v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);
    int     maximumLength() const;
    void    setMaximumLength(int v);
    int     cursorPosition() const;
    void    setCursorPosition(int v);
    bool    overwriteMode() const;
    void    setOverwriteMode(bool v);
    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(const tui::KeyEvent& e) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    bool cursorInfo(int& col, int& row, int& shapeCode) const override;

signals:
    void textChanged();
    void placeholderTextChanged();
    void fgChanged();
    void bgChanged();
    void maximumLengthChanged();
    void cursorPositionChanged();
    void overwriteModeChanged();
    void accepted();
    // Emitted when Up/Down arrive and the Input has no use for them. Lets a
    // host drive history recall or suggestions without depending on Screen
    // key-dispatch order (directional focus-nav would otherwise swallow them).
    void upPressed();
    void downPressed();
    // Emitted when Tab is delivered to the Input — i.e. only when the host has
    // opted in via `acceptsTab: true` (otherwise the Screen moves focus). Lets a
    // host drive Tab completion without depending on Screen key-dispatch order.
    void tabPressed();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Input"); }
    TuiItem* createDefaultAppearance() override;

private:
    void ensureCursorVisible();
    void deleteWordBefore();

    QString m_text;
    QString m_placeholderText;
    int     m_fg = -1;
    int     m_bg = -1;
    int     m_maximumLength = 0;
    int     m_cursorPos = 0;
    int     m_scrollOffset = 0;
    bool    m_overwriteMode = false;
};
