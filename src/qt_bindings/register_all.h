#pragma once

class QQmlEngine;

// Single source of truth for which Qt classes are exposed as JS globals.
// v0.1 stub: no bindings yet. Wrappers will be added per CLAUDE.md step 6+.
void registerQtBindings(QQmlEngine& engine);
