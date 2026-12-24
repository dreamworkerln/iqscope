#pragma once

#include <QDebug>
#include <QFile>
#include <QWheelEvent>
#include <chrono>
#include <cstdint>

namespace iqscope::app::wheeltrace {
// Spectrogram widgets and frameSwapped callbacks run on the GUI thread.
inline const bool enabled = qEnvironmentVariableIntValue("IQSCOPE_WHEEL_TRACE") == 1;
inline std::uint64_t inputId{};

inline qint64 nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

// Keep measurements out of the bounded application log queue. The file
// belongs to the GUI thread and is flushed periodically, never per frame.
inline QFile* output{};
template <typename... Args> void log(const char* format, Args... args) {
    if (!output)
        return;
    auto line = QString::asprintf(format, args...).toUtf8();
    line.append('\n');
    output->write(line);
}

inline void input(const QWheelEvent& event, bool surface, bool native) {
    if (!enabled)
        return;
    if (!native || event.modifiers() != Qt::NoModifier)
        ++inputId;
    log("WTRACE wheel t_us=%lld id=%llu mode=%s native=%d qt_ms=%lu dx=%d dy=%d mods=%x x=%.1f y=%.1f",
          nowUs(), static_cast<qulonglong>(inputId), surface ? "3d" : "2d", native,
          static_cast<unsigned long>(event.timestamp()), event.angleDelta().x(), event.angleDelta().y(),
          static_cast<unsigned>(event.modifiers().toInt()), event.position().x(), event.position().y());
}
} // namespace iqscope::app::wheeltrace
