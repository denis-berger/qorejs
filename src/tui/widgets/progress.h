#pragma once

#include "../tui-item.h"

class TuiProgressAppearance;  // C++ default appearance (defined in progress.cpp)

// Model-B canonical host for Progress.
class TuiProgress : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Progress)

    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(QString filledChar READ filledChar WRITE setFilledChar NOTIFY filledCharChanged)
    Q_PROPERTY(QString emptyChar READ emptyChar WRITE setEmptyChar NOTIFY emptyCharChanged)
    Q_PROPERTY(bool showPercent READ showPercent WRITE setShowPercent NOTIFY showPercentChanged)

public:
    explicit TuiProgress(QObject* parent = nullptr);

    qreal   value() const;
    void    setValue(qreal v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);
    QString filledChar() const;
    void    setFilledChar(const QString& v);
    QString emptyChar() const;
    void    setEmptyChar(const QString& v);
    bool    showPercent() const;
    void    setShowPercent(bool v);

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void valueChanged();
    void fgChanged();
    void bgChanged();
    void filledCharChanged();
    void emptyCharChanged();
    void showPercentChanged();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Progress"); }
    TuiItem* createDefaultAppearance() override;

private:
    qreal    m_value = 0.0;
    int      m_fg = -1;
    int      m_bg = -1;
    QString  m_filledChar = QStringLiteral("█");
    QString  m_emptyChar  = QStringLiteral("░");
    bool     m_showPercent = false;
};
