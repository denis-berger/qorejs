#pragma once

#include <QDateTime>
#include <QObject>

class JsDateTime : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsDateTime() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsDateTime(const QString& iso)
        : QObject(nullptr), m_dt(QDateTime::fromString(iso, Qt::ISODate)) {}

    Q_INVOKABLE QString toString() const  { return m_dt.toString(Qt::ISODate); }
    Q_INVOKABLE QString format(const QString& fmt) const { return m_dt.toString(fmt); }

    Q_INVOKABLE qint64 toSecsSinceEpoch() const  { return m_dt.toSecsSinceEpoch(); }
    Q_INVOKABLE qint64 toMSecsSinceEpoch() const { return m_dt.toMSecsSinceEpoch(); }

    Q_INVOKABLE void setSecsSinceEpoch(qint64 s) { m_dt.setSecsSinceEpoch(s); }
    Q_INVOKABLE void setMSecsSinceEpoch(qint64 ms) { m_dt.setMSecsSinceEpoch(ms); }

    Q_INVOKABLE int year() const    { return m_dt.date().year(); }
    Q_INVOKABLE int month() const   { return m_dt.date().month(); }
    Q_INVOKABLE int day() const     { return m_dt.date().day(); }
    Q_INVOKABLE int hour() const    { return m_dt.time().hour(); }
    Q_INVOKABLE int minute() const  { return m_dt.time().minute(); }
    Q_INVOKABLE int second() const  { return m_dt.time().second(); }

    Q_INVOKABLE bool isValid() const { return m_dt.isValid(); }

    // Unlike Qt's, these change the object and return nothing.
    Q_INVOKABLE void addDays(qint64 n)    { m_dt = m_dt.addDays(n); }
    Q_INVOKABLE void addMonths(int n)     { m_dt = m_dt.addMonths(n); }
    Q_INVOKABLE void addYears(int n)      { m_dt = m_dt.addYears(n); }
    Q_INVOKABLE void addSecs(qint64 s)    { m_dt = m_dt.addSecs(s); }
    Q_INVOKABLE void addMSecs(qint64 ms)  { m_dt = m_dt.addMSecs(ms); }

    Q_INVOKABLE qint64 secsTo(qint64 epoch) const {
        return m_dt.secsTo(QDateTime::fromSecsSinceEpoch(epoch));
    }

private:
    QDateTime m_dt;
};
