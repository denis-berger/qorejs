#include "register_all.h"

#include <QQmlEngine>

void registerQtBindings(QQmlEngine& engine) {
    (void)engine;
    // Intentionally empty in this bootstrap. Wrappers (QFile, QProcess, ...)
    // land in subsequent steps per CLAUDE.md.
}
