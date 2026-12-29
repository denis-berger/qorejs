#pragma once

#include "widget.h"

// A bar for a value from 0 to 1.
class TuiProgress : public TuiWidget {
    Q_OBJECT
    QML_NAMED_ELEMENT(Progress)

    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QString filledChar READ filledChar WRITE setFilledChar NOTIFY filledCharChanged)
    Q_PROPERTY(QString emptyChar READ emptyChar WRITE setEmptyChar NOTIFY emptyCharChanged)
    Q_PROPERTY(bool showPercent READ showPercent WRITE setShowPercent NOTIFY showPercentChanged)

public:
    explicit TuiProgress(QObject* parent = nullptr);

    qreal   value() const;
    void    setValue(qreal v);
    QString filledChar() const;
    void    setFilledChar(const QString& v);
    QString emptyChar() const;
    void    setEmptyChar(const QString& v);
    bool    showPercent() const;
    void    setShowPercent(bool v);

signals:
    void valueChanged();
    void filledCharChanged();
    void emptyCharChanged();
    void showPercentChanged();

protected:
    QString skinRoleName() const override { return QStringLiteral("Progress"); }
    void    drawLook(TuiPainter* p) override;
    YGSize  measureLook(const tui::MeasureConstraint& c) override;
    bool    lookFills() const override { return true; }

private:
    qreal    m_value = 0.0;
    QString  m_filledChar = QStringLiteral("█");
    QString  m_emptyChar  = QStringLiteral("░");
    bool     m_showPercent = false;
};
