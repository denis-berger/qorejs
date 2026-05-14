#pragma once

class QQmlEngine;
class EventTracker;

// Single source of truth for which Qt classes are exposed as JS globals.
// The tracker is plumbed in so wrappers that own long-lived async work
// (QTimer, QFileSystemWatcher) can retain/release auto-quit refcounts.
void registerQtBindings(QQmlEngine& engine, EventTracker& tracker);
