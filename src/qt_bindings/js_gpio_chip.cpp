#include "js_gpio_chip.h"
#include "js_gpio_line.h"

#include "event_tracker.h"

#include <QQmlEngine>
#include <gpiod.hpp>

thread_local EventTracker* JsGpioChip::s_tracker = nullptr;

JsGpioChip::JsGpioChip(const QString& path)
{
    try {
        m_chip = std::make_unique<gpiod::chip>(path.toStdString());
    } catch (...) {
        // isOpen() returns false; user checks with isOpen() before proceeding.
    }
}

JsGpioChip::JsGpioChip(int index)
    : JsGpioChip(QStringLiteral("/dev/gpiochip%1").arg(index))
{}

JsGpioChip::~JsGpioChip() {
    close();
}

bool JsGpioChip::isOpen() const {
    return m_chip && static_cast<bool>(*m_chip);
}

QString JsGpioChip::name() const {
    if (!isOpen()) return {};
    try {
        return QString::fromStdString(m_chip->get_info().name());
    } catch (...) { return {}; }
}

QString JsGpioChip::label() const {
    if (!isOpen()) return {};
    try {
        return QString::fromStdString(m_chip->get_info().label());
    } catch (...) { return {}; }
}

int JsGpioChip::numLines() const {
    if (!isOpen()) return 0;
    try {
        return int(m_chip->get_info().num_lines());
    } catch (...) { return 0; }
}

JsGpioLine* JsGpioChip::makeRequest(int offset,
                                     gpiod::line::direction dir,
                                     gpiod::line::edge edgeDetect,
                                     gpiod::line::value initValue)
{
    if (!isOpen()) return nullptr;
    try {
        gpiod::line_settings settings;
        settings.set_direction(dir);
        if (dir == gpiod::line::direction::INPUT)
            settings.set_edge_detection(edgeDetect);
        else
            settings.set_output_value(initValue);

        auto req = m_chip->prepare_request()
                       .set_consumer("qorejs")
                       .add_line_settings(gpiod::line::offset(offset), settings)
                       .do_request();

        auto* line = new JsGpioLine(std::move(req), offset,
                                    dir == gpiod::line::direction::OUTPUT,
                                    s_tracker, this);
        QQmlEngine::setObjectOwnership(line, QQmlEngine::CppOwnership);
        return line;
    } catch (...) {
        return nullptr;
    }
}

JsGpioLine* JsGpioChip::requestInput(int offset) {
    return makeRequest(offset,
                       gpiod::line::direction::INPUT,
                       gpiod::line::edge::BOTH,
                       gpiod::line::value::INACTIVE);
}

JsGpioLine* JsGpioChip::requestOutput(int offset, int initialValue) {
    return makeRequest(offset,
                       gpiod::line::direction::OUTPUT,
                       gpiod::line::edge::NONE,
                       initialValue ? gpiod::line::value::ACTIVE
                                    : gpiod::line::value::INACTIVE);
}

void JsGpioChip::close() {
    if (m_chip) {
        try { m_chip->close(); } catch (...) {}
        m_chip.reset();
    }
}
