#pragma once

#include "widget.h"

// What Button, Checkbox and RadioButton have in common: a text beside four cells of decoration, and
// Enter, Space or a click for it.
class TuiAbstractButton : public TuiWidget {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)

public:
    explicit TuiAbstractButton(QObject* parent = nullptr);

    QString      text() const { return m_text; }
    virtual void setText(const QString& v);

    bool keyEvent(const tui::KeyEvent& e) override;
    void mousePressEvent(TuiMouseEvent* event) override;

signals:
    void textChanged();

protected:
    // The user has pressed it.
    virtual void activate() = 0;
    YGSize       measureLook(const tui::MeasureConstraint& c) override;

    QString m_text;
};
