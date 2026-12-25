#pragma once

#include "ViewerWheelTrace.hpp"
#include "ViewerX11Wheel.hpp"
#include "iqscope/logging/Logger.hpp"
#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QTimer>
#include <cstdlib>
#include <cstring>
#include <memory>
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
#include <xcb/xcb.h>
#endif

namespace iqscope::app::wheeltrace {

class Recorder final : public QObject, public QAbstractNativeEventFilter {
  public:
    explicit Recorder(QApplication& app) {
        const QDir dir(QString::fromStdString(logging::defaultLogDirectory().string()));
        const QString name = QStringLiteral("wheel-iqscope-%1-%2.log")
                                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")))
                                 .arg(app.applicationPid());
        file_.setFileName(dir.filePath(name));
        if (!dir.mkpath(QStringLiteral(".")) || !file_.open(QIODevice::NewOnly | QIODevice::WriteOnly)) {
            qWarning() << "Wheel trace unavailable:" << file_.errorString();
            return;
        }
        output = &file_;
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
        opcode_ = x11wheel::opcode(app);
#endif
        log("WTRACE start t_us=%lld unix_ms=%lld platform=%s xi_opcode=%d", nowUs(),
            QDateTime::currentMSecsSinceEpoch(), qPrintable(app.platformName()), opcode_);
        log("WTRACE mode t_us=%lld requested=%s compress=%d", nowUs(), x11wheel::mode.constData(),
            QCoreApplication::testAttribute(Qt::AA_CompressHighFrequencyEvents));
        file_.flush();
        qInfo() << "Wheel trace:" << file_.fileName();
        connect(&flush_, &QTimer::timeout, this, [this] { file_.flush(); });
        flush_.start(250);
        app.installNativeEventFilter(this);
        app.installEventFilter(this);
    }

    ~Recorder() override {
        if (!output)
            return;
        qApp->removeNativeEventFilter(this);
        qApp->removeEventFilter(this);
        log("WTRACE stop t_us=%lld native=%llu qt=%llu handled=%llu moves=%llu",
            nowUs(), native_, qt_,
            static_cast<qulonglong>(inputId), moves_);
        output = nullptr;
    }

    bool eventFilter(QObject* receiver, QEvent* event) override {
        // Count window motion without per-move I/O: the compression toggle
        // changes GUI traffic even on mice with discrete wheel buttons.
        if (event->type() == QEvent::MouseMove && receiver->isWindowType())
            ++moves_;
        // One window delivery precedes widget dispatch and parent propagation.
        if (event->type() == QEvent::Wheel && receiver->isWindowType()) {
            const auto& wheel = *static_cast<QWheelEvent*>(event);
            log("WTRACE qt_window t_us=%lld seq=%llu qt_ms=%lu dx=%d dy=%d px=%d py=%d",
                nowUs(), ++qt_, static_cast<unsigned long>(wheel.timestamp()), wheel.angleDelta().x(),
                wheel.angleDelta().y(), wheel.pixelDelta().x(), wheel.pixelDelta().y());
        }
        return false;
    }

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
        if (type != "xcb_generic_event_t" || !message)
            return false;
        const int kind = static_cast<xcb_generic_event_t*>(message)->response_type & 0x7f;
        if (kind == XCB_BUTTON_PRESS || kind == XCB_BUTTON_RELEASE) {
            const auto& button = *static_cast<xcb_button_press_event_t*>(message);
            if (button.detail >= 4 && button.detail <= 7)
                log("WTRACE x11 t_us=%lld seq=%llu x_ms=%u kind=%d button=%d window=%u",
                    nowUs(), ++native_, button.time, kind, button.detail, button.event);
        } else if (kind == XCB_GE_GENERIC && opcode_) {
            const auto& event = *static_cast<xcb_ge_generic_event_t*>(message);
            if (event.extension == opcode_)
                deviceEvent(event);
        }
#else
        Q_UNUSED(type);
        Q_UNUSED(message);
#endif
        return false;
    }

  private:
#if defined(IQSCOPE_HAVE_XCB) && QT_CONFIG(xcb)
    void deviceEvent(const xcb_ge_generic_event_t& event) {
        // XI2 DeviceEvent: the first 32 wire bytes precede XCB's full_sequence.
        // Do not inspect keyboard events or record pointer coordinates.
        constexpr int press = 4, motion = 6;
        if (event.event_type < press || event.event_type > motion || event.length < 12)
            return;
        struct Header {
            quint16 device;
            quint32 time;
            quint32 detail;
        };
        Header header{};
        // deviceid starts at byte 10, time at 12. Copy fields independently of padding.
        const auto* bytes = reinterpret_cast<const unsigned char*>(&event);
        std::memcpy(&header.device, bytes + 10, 2);
        std::memcpy(&header.time, bytes + 12, 4);
        std::memcpy(&header.detail, bytes + 16, 4);
        if (event.event_type == motion) {
            // Smooth scrolling uses XI_Motion valuators. Omit the two pointer axes.
            quint16 buttons{}, valuators{};
            std::memcpy(&buttons, bytes + 52, 2);
            std::memcpy(&valuators, bytes + 54, 2);
            if (!valuators || event.length < 12U + buttons + valuators)
                return;
            const auto* mask = bytes + 84 + 4 * buttons;
            const auto* values = mask + 4 * valuators;
            auto remaining = event.length - 12U - buttons - valuators;
            // XI2 lists one FP3232 value per set bit, in axis order. Smooth
            // wheel deltas are derived from consecutive absolute axis values.
            for (unsigned axis = 0; axis < 32U * valuators; ++axis) {
                if (!(mask[axis / 8] & (1U << (axis % 8))))
                    continue;
                if (remaining < 2)
                    return;
                if (axis >= 2) {
                    qint32 whole{};
                    quint32 fraction{};
                    std::memcpy(&whole, values, 4);
                    std::memcpy(&fraction, values + 4, 4);
                    log("WTRACE xi_motion t_us=%lld x_ms=%u device=%d axis=%u whole=%d fraction=%u",
                        nowUs(), header.time, header.device, axis, whole, fraction);
                }
                values += 8;
                remaining -= 2;
            }
        } else if (header.detail >= 4 && header.detail <= 7) {
            log("WTRACE xi_button t_us=%lld seq=%llu x_ms=%u device=%d kind=%d button=%u", nowUs(),
                ++native_, header.time, header.device, event.event_type, header.detail);
        }
    }
#endif
    QFile file_;
    QTimer flush_;
    int opcode_{};
    qulonglong native_{};
    qulonglong qt_{};
    qulonglong moves_{};
};
} // namespace iqscope::app::wheeltrace
