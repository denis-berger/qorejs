#pragma once

#include <QObject>
#include <gpiod.hpp>
#include <memory>

class EventTracker;
class JsGpioLine;

// JS-facing libgpiod chip wrapper. Registered as "GpioChip" in the engine.
//
// Usage:
//   var chip = new GpioChip("/dev/gpiochip0");  // or new GpioChip(0)
//   var btn = chip.requestInput(4);             // GPIO offset 4, edge detection
//   btn.edgeEvent.connect(function(type, offset) { ... });
//   var led = chip.requestOutput(17, 0);        // offset 17, initial LOW
//   led.setValue(1);
//   led.release();
//   chip.close();
class JsGpioChip : public QObject {
    Q_OBJECT
public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    // Open chip by device path (e.g. "/dev/gpiochip0").
    Q_INVOKABLE explicit JsGpioChip(const QString& path);

    // Open chip by index — opens /dev/gpiochipN.
    Q_INVOKABLE explicit JsGpioChip(int index);

    ~JsGpioChip() override;

    Q_INVOKABLE bool    isOpen()   const;
    Q_INVOKABLE QString name()     const;
    Q_INVOKABLE QString label()    const;
    Q_INVOKABLE int     numLines() const;

    // Request an input line with both-edge detection enabled.
    // Returns a GpioLine object; caller connects edgeEvent signal.
    Q_INVOKABLE JsGpioLine* requestInput(int offset);

    // Request an output line with the given initial value (0 or 1).
    Q_INVOKABLE JsGpioLine* requestOutput(int offset, int initialValue = 0);

    Q_INVOKABLE void close();

private:
    JsGpioLine* makeRequest(int offset,
                             gpiod::line::direction dir,
                             gpiod::line::edge edgeDetect,
                             gpiod::line::value initValue);

    std::unique_ptr<gpiod::chip> m_chip;
    static thread_local EventTracker* s_tracker;
};
