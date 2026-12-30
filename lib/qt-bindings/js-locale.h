#pragma once

#include <QDateTime>
#include <QLocale>
#include <QObject>
#include <QString>
#include <cmath>

// QLocale, a value type.
//
//   var loc = new QLocale("de_DE");         // without a name the system's
//   loc.formatNumber(1234.5);               // "1.234,5"
//   loc.toCurrencyString(9.99);             // "9,99 €"
//   loc.formatDateTime(Date.now(), "yyyy-MM-dd hh:mm");
//
// What cannot be parsed is 0 or NaN.
class JsLocale : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsLocale() : QObject(nullptr), m_loc() {}
    Q_INVOKABLE explicit JsLocale(const QString& name) : QObject(nullptr), m_loc(name) {}

    Q_INVOKABLE QString name() const      { return m_loc.name(); }
    Q_INVOKABLE QString bcp47Name() const { return m_loc.bcp47Name(); }
    Q_INVOKABLE QString language() const  { return QLocale::languageToString(m_loc.language()); }
    // Qt 6.6 has territory() for it; this works with 6.5.
    Q_INVOKABLE QString country() const {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        return QLocale::territoryToString(m_loc.territory());
#else
        return QLocale::countryToString(m_loc.country());
#endif
    }

    Q_INVOKABLE QString decimalPoint() const   { return m_loc.decimalPoint(); }
    Q_INVOKABLE QString groupSeparator() const { return m_loc.groupSeparator(); }
    Q_INVOKABLE QString percent() const        { return m_loc.percent(); }
    Q_INVOKABLE QString zeroDigit() const      { return m_loc.zeroDigit(); }
    Q_INVOKABLE QString negativeSign() const   { return m_loc.negativeSign(); }
    Q_INVOKABLE QString positiveSign() const   { return m_loc.positiveSign(); }
    Q_INVOKABLE QString currencySymbol() const { return m_loc.currencySymbol(); }

    // Not `toString`: V4 calls its own (quirk #11). A whole number goes to Qt's qint64 formatter, for
    // "1.234.567" instead of "1,23457E+06"; an overload could not tell, every JS number is a double.
    Q_INVOKABLE QString formatNumber(double n) const {
        if (n >= -9.2e18 && n <= 9.2e18 && std::trunc(n) == n)
            return m_loc.toString(static_cast<qint64>(n));
        return m_loc.toString(n);
    }
    Q_INVOKABLE QString formatNumber(double n, int precision) const { return m_loc.toString(n, 'g', precision); }

    Q_INVOKABLE QString toCurrencyString(double n) const { return m_loc.toCurrencyString(n); }

    // Without `fmt` the locale's short format.
    Q_INVOKABLE QString formatDateTime(qint64 msSinceEpoch, const QString& fmt = {}) const {
        const auto dt = QDateTime::fromMSecsSinceEpoch(msSinceEpoch);
        return fmt.isEmpty() ? m_loc.toString(dt, QLocale::ShortFormat)
                             : m_loc.toString(dt, fmt);
    }

    Q_INVOKABLE int toInt(const QString& s) const {
        bool ok = false;
        const int v = m_loc.toInt(s, &ok);
        return ok ? v : 0;
    }
    Q_INVOKABLE double toDouble(const QString& s) const {
        bool ok = false;
        const double v = m_loc.toDouble(s, &ok);
        return ok ? v : qQNaN();
    }

private:
    QLocale m_loc;
};
