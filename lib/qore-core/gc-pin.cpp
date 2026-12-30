#include "gc-pin.h"

#include <QList>
#include <QPointer>

namespace {
thread_local QList<QPointer<QObject>> t_leftovers;
}

// -----------------------------------------------------------------------------

void GcPin::deleteLeftover(QObject* o)
{
    t_leftovers.append(o);
    o->deleteLater();
}

// -----------------------------------------------------------------------------

void GcPin::deleteLeftovers()
{
    // One of them may delete another.
    while (!t_leftovers.isEmpty())
        delete t_leftovers.takeFirst().data();
}
