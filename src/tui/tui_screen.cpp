#include "tui_screen.h"

#include "terminal/raw_mode.h"

#include <QCoreApplication>
#include <QQmlEngine>
#include <QThread>

#include <unistd.h>

TuiScreen* TuiScreen::s_active = nullptr;

TuiScreen::TuiScreen(QObject* parent) : QObject(parent) {}

TuiScreen::~TuiScreen() {
    if (s_active == this) s_active = nullptr;
}

void TuiScreen::componentComplete() {
    QQmlEngine* eng = qmlEngine(this);

    auto fail = [&](const char* msg) {
        if (eng) eng->throwError(QString::fromLatin1(msg));
    };

    if (s_active) {
        fail("Tui.Screen: only one instance allowed per process");
        return;
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread()) {
        fail("Tui.Screen: cannot be constructed on a worker thread");
        return;
    }
    if (!isatty(STDOUT_FILENO)) {
        fail("Tui.Screen: stdout is not a terminal");
        return;
    }

    s_active   = this;
    m_rawMode  = std::make_unique<RawMode>();
}
