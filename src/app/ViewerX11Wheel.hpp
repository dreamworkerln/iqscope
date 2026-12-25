#pragma once

#include <QApplication>
#include <QByteArray>
#include <QPointF>
#include <optional>

namespace iqscope::app::x11wheel {
// Choose one input path per process. Compression affects every Qt window.
inline const QByteArray mode = [] {
#ifdef IQSCOPE_PROFILING
    const auto requested = qgetenv("IQSCOPE_WHEEL_MODE");
    if (!requested.isEmpty())
        return requested;
#endif
    return qEnvironmentVariableIntValue("IQSCOPE_X11_WHEEL") == 1 ? QByteArray("C") : QByteArray("B");
}();
} // namespace iqscope::app::x11wheel

#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
#include <cstdlib>
#include <cstring>
#include <memory>
#include <xcb/xcb.h>

namespace iqscope::app::x11wheel {
inline int opcode(QApplication& app) {
    if (auto* x11 = app.nativeInterface<QNativeInterface::QX11Application>()) {
        auto* connection = x11->connection();
        if (!connection)
            return 0;
        constexpr char extension[] = "XInputExtension";
        const auto request = xcb_query_extension(connection, sizeof(extension) - 1, extension);
        const std::unique_ptr<xcb_query_extension_reply_t, decltype(&std::free)> reply(
            xcb_query_extension_reply(connection, request, nullptr), &std::free);
        if (reply && reply->present)
            return reply->major_opcode;
    }
    return 0;
}

struct Step {
    quint32 timestamp;
    quint32 window;
    QPointF position;
    int direction;
    quint16 device;
    quint16 source;
    quint32 modifiers;
};

template <typename T> T field(const unsigned char* bytes, int offset) {
    T value{};
    std::memcpy(&value, bytes + offset, sizeof(T));
    return value;
}

// XInput2 DeviceEvent, with XCB's extra full_sequence word at wire offset 32.
// Only the master press is authoritative. Its source device also reports the
// press, and either notification can precede the other at the same timestamp.
inline std::optional<Step> decode(const xcb_ge_generic_event_t& event, int extension) {
    constexpr int xiButtonPress = 4;
    if ((event.response_type & 0x7f) != XCB_GE_GENERIC || event.extension != extension ||
        event.event_type != xiButtonPress || event.length < 12)
        return std::nullopt;
    const auto* bytes = reinterpret_cast<const unsigned char*>(&event);
    const auto button = field<quint32>(bytes, 16);
    const auto device = field<quint16>(bytes, 10);
    const auto source = field<quint16>(bytes, 56);
    const auto effective = field<quint32>(bytes, 76);
    constexpr unsigned shortcuts =
        XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1 | XCB_MOD_MASK_4;
    if (button != 4 && button != 5)
        return std::nullopt;
    const QPointF position(field<qint32>(bytes, 44) / 65536., field<qint32>(bytes, 48) / 65536.);
    return Step{
        field<quint32>(bytes, 12), field<quint32>(bytes, 24), position, button == 4 ? 1 : -1, device, source, effective & shortcuts};
}
} // namespace iqscope::app::x11wheel
#endif
