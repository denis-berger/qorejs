#pragma once

#include <QDateTime>
#include <QLocale>
#include <QObject>
#include <QString>
#include <cmath>

// `QLocale` — locale-aware number/date/currency formatting and parsing
// (Python `locale`/Babel, Node `Intl`). QtCore only. Value-type wrapped as a
// QObject-with-member (CLAUDE.md value-type pattern, mirroring js-date-time.h /
// js-elapsed-timer.h).
//
//   var loc = new QLocale("de_DE");
//   loc.formatNumber(1234.5);               // "1.234,5"
//   loc.toCurrencyString(9.99);             // "9,99 €"
//   loc.formatDateTime(Date.now(), "yyyy-MM-dd hh:mm");
//
// No-arg ctor → system default locale; "C" name → POSIX/neutral. Date/time is
// taken by epoch-ms because a JsDateTime wrapper can't bind to a typed C++ ref
// (quirk #12). Parsing returns 0 / NaN on failure rather than throwing.
// `formatNumber`/`toCurrencyString` are double-only (a qint64 overload is
// unreachable from JS — every JS number is a double; quirk #11 corollary).
class JsLocale : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsLocale() : QObject(nullptr), m_loc() {}
    Q_INVOKABLE explicit JsLocale(const QString& name) : QObject(nullptr), m_loc(name) {}

    // Identity.
    Q_INVOKABLE QString name() const      { return m_loc.name(); }
    Q_INVOKABLE QString bcp47Name() const { return m_loc.bcp47Name(); }
    Q_INVOKABLE QString language() const  { return QLocale::languageToString(m_loc.language()); }
    // country()/countryToString() deprecated in Qt 6.6 for territory(); keep
    // the 6.5 baseline working.
    Q_INVOKABLE QString country() const {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        return QLocale::territoryToString(m_loc.territory());
#else
        return QLocale::countryToString(m_loc.country());
#endif
    }

    // Symbols / separators.
    Q_INVOKABLE QString decimalPoint() const   { return m_loc.decimalPoint(); }
    Q_INVOKABLE QString groupSeparator() const { return m_loc.groupSeparator(); }
    Q_INVOKABLE QString percent() const        { return m_loc.percent(); }
    Q_INVOKABLE QString zeroDigit() const      { return m_loc.zeroDigit(); }
    Q_INVOKABLE QString negativeSign() const   { return m_loc.negativeSign(); }
    Q_INVOKABLE QString positiveSign() const   { return m_loc.positiveSign(); }
    Q_INVOKABLE QString currencySymbol() const { return m_loc.currencySymbol(); }

    // Number formatting. Named `formatNumber`, not `toString` — V4 resolves
    // `Object.prototype.toString` over a Q_INVOKABLE of that name (the same
    // clash that renamed JsDateTime::toString→format, quirk #11). There is no
    // qint64 overload: every JS number arrives as a double, so a
    // qint64-vs-double pair at arity 1 routes integers to the double overload
    // (corollary of quirk #11 — V4 has no integer type to disambiguate on).
    // Integer-valued doubles are routed to the qint64 formatter internally so
    // 1234567 renders grouped ("1.234.567"), not scientific ("1,23457E+06").
    Q_INVOKABLE QString formatNumber(double n) const {
        if (n >= -9.2e18 && n <= 9.2e18 && std::trunc(n) == n)
            return m_loc.toString(static_cast<qint64>(n));
        return m_loc.toString(n);
    }
    Q_INVOKABLE QString formatNumber(double n, int precision) const { return m_loc.toString(n, 'g', precision); }

    // Currency (double only — same qint64-overload reasoning as formatNumber).
    Q_INVOKABLE QString toCurrencyString(double n) const { return m_loc.toCurrencyString(n); }

    // Date/time by epoch-ms (empty fmt → QLocale short format).
    Q_INVOKABLE QString formatDateTime(qint64 msSinceEpoch, const QString& fmt = {}) const {
        const auto dt = QDateTime::fromMSecsSinceEpoch(msSinceEpoch);
        return fmt.isEmpty() ? m_loc.toString(dt, QLocale::ShortFormat)
                             : m_loc.toString(dt, fmt);
    }

    // Parsing — 0 / NaN on failure (no throw).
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
