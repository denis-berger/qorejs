#include "js_gpio_line.h"

#include "event_tracker.h"

#include <QSocketNotifier>
#include <gpiod.hpp>

JsGpioLine::JsGpioLine(gpiod::line_request&& req,
                       int offset,
                       bool isOutput,
                       EventTracker* tracker,
                       QObject* parent)
    : QObject(parent)
    , m_request(std::move(req))
    , m_evBuf(16)
    , m_offset(offset)
    , m_isOutput(isOutput)
    , m_tracker(tracker)
{
    if (!m_isOutput)
        startWatching();
}

JsGpioLine::~JsGpioLine() {
    // release() handles cleanup; call it here in case the user didn't.
    if (static_cast<bool>(m_request))
        release();
}

bool JsGpioLine::isValid() const {
    return static_cast<bool>(m_request);
}

int JsGpioLine::getValue() {
    if (!isValid()) return -1;
    try {
        auto v = m_request.get_value(gpiod::line::offset(m_offset));
        return (v == gpiod::line::value::ACTIVE) ? 1 : 0;
    } catch (...) {
        return -1;
    }
}

void JsGpioLine::setValue(int value) {
    if (!isValid()) return;
    try {
        m_request.set_value(gpiod::line::offset(m_offset),
                            value ? gpiod::line::value::ACTIVE
                                  : gpiod::line::value::INACTIVE);
    } catch (...) {}
}

void JsGpioLine::release() {
    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
        m_notifier = nullptr;
    }
    if (m_retained && m_tracker) {
        m_tracker->release();
        m_retained = false;
    }
    try {
        if (static_cast<bool>(m_request))
            m_request.release();
    } catch (...) {}
}

void JsGpioLine::startWatching() {
    int fd = -1;
    try {
        fd = m_request.fd();
    } catch (...) {
        return;
    }
    if (fd < 0) return;

    m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated,
            this, &JsGpioLine::onFdReady);

    if (m_tracker) {
        m_tracker->retain();
        m_retained = true;
    }
}

void JsGpioLine::onFdReady() {
    try {
        std::size_t n = m_request.read_edge_events(m_evBuf);
        for (std::size_t i = 0; i < n; ++i) {
            const auto& ev = m_evBuf.get_event(unsigned(i));
            int type = (ev.type() == gpiod::edge_event::event_type::RISING_EDGE)
                       ? RisingEdge : FallingEdge;
            emit edgeEvent(type, int(ev.line_offset()));
        }
    } catch (...) {}
}
