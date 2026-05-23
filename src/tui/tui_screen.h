#pragma once

#include <QObject>
#include <QtQml/QQmlParserStatus>

#include <memory>

class RawMode;

// v0.7 milestone-1 stub: claims the terminal (raw mode + alt screen +
// cursor hide) on `Component.onCompleted`, releases it on destruction.
// No rendering, no items, no input parsing yet. Single-instance
// (process-wide) and main-thread only — enforced via componentComplete().
class TuiScreen : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)

public:
    explicit TuiScreen(QObject* parent = nullptr);
    ~TuiScreen() override;

    void classBegin() override {}
    void componentComplete() override;

private:
    std::unique_ptr<RawMode> m_rawMode;
    static TuiScreen*        s_active;
};
