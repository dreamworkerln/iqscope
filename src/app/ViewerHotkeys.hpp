#pragma once

#include <QGuiApplication>
#include <QKeyEvent>

namespace iqscope::app {

// Only command handlers use physical positions. Keep text, IME, mnemonics
// and editing shortcuts in the currently selected keyboard layout.
[[nodiscard]] inline int shortcutKey(const QKeyEvent& event) {
#ifdef Q_OS_LINUX
    // Qt XCB and Wayland expose XKB keycodes (evdev + 8).
    static const bool xkb = QGuiApplication::platformName() == QStringLiteral("xcb") ||
                            QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
    const auto scan = event.nativeScanCode();
    if (xkb && scan) {
        const auto row = [](quint32 offset, QStringView labels) {
            return offset < static_cast<quint32>(labels.size()) ? int(labels.at(offset).unicode()) : 0;
        };
        if (const auto key = row(scan - 24U, u"QWERTYUIOP"))
            return key;
        if (const auto key = row(scan - 38U, u"ASDFGHJKL"))
            return key;
        if (const auto key = row(scan - 52U, u"ZXCVBNM"))
            return key;
        return event.key();
    }
#endif
    // Synthetic Qt events and backends without physical scan codes.
    const auto code = event.key();
    if (code >= 0x400 && code < 0x500) {
        const auto index = QStringLiteral("ЙЦУКЕНГШЩЗФЫВАПРОЛДЯЧСМИТЬ")
                               .indexOf(QChar(static_cast<char16_t>(code)).toUpper());
        if (index >= 0)
            return QStringLiteral("QWERTYUIOPASDFGHJKLZXCVBNM").at(index).unicode();
    }
    return code;
}
} // namespace iqscope::app
