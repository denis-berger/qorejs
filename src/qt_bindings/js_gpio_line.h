#pragma once

#include <QObject>
#include <gpiod.hpp>
#include <memory>

class EventTracker;
class QSocketNotifier;

// Represents an active GPIO line request (one or more lines on the same chip).
// Returned by GpioChip.requestInput() and GpioChip.requestOutput().
// Not directly instantiable from JS.
//
// Input lines (direction == "input") retain the EventTracker while active so
// edge-event callbacks keep the loop alive. Call release() when done.
// Output lines do not retain — set values and release() explicitly.
class JsGpioLine : public QObject {
    Q_OBJECT
public:
    enum EdgeType {
        RisingEdge  = 1,
        FallingEdge = 2,
    };
    Q_ENUM(EdgeType)

    // Takes ownership of the line_request.
    JsGpioLine(gpiod::line_request&& req,
               int offset,
               bool isOutput,
               EventTracker* tracker,
               QObject* parent = nullptr);
    ~JsGpioLine() override;

    // Read the current logical value of the line (0 or 1).
    Q_INVOKABLE int getValue();

    // Set the logical value of the line (output lines only). 0 or 1.
    Q_INVOKABLE void setValue(int value);

    // Line offset on the chip.
    Q_INVOKABLE int offset() const { return m_offset; }

    // Whether the request is still valid (not yet released).
    Q_INVOKABLE bool isValid() const;

    // Release the GPIO line request and stop edge event monitoring.
    Q_INVOKABLE void release();

signals:
    // Emitted for each edge event on an input line.
    // type is RisingEdge or FallingEdge; offset is the line offset.
    void edgeEvent(int type, int offset);

private slots:
    void onFdReady();

private:
    void startWatching();

    gpiod::line_request m_request;
    gpiod::edge_event_buffer m_evBuf;
    int m_offset;
    bool m_isOutput;
    EventTracker* m_tracker;
    QSocketNotifier* m_notifier = nullptr;
    bool m_retained = false;
};
