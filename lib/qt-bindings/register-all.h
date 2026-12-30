#pragma once

class QQmlEngine;
class EventTracker;

// Makes the Qt classes of QtCore globals of the engine. `tracker` is for those that keep the process.
void registerQtBindings(QQmlEngine& engine, EventTracker& tracker);
