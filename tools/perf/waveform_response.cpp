#include "PrototypeSignal.hpp"
#include "WaveformPrototype.hpp"
#include "iqscope/io/IqWaveform.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QPushButton>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace iqscope::io {

WaveformReadResult readWaveformForProbe(const IIqDataSource&, SampleRange, std::size_t, std::stop_token);
std::atomic<std::int64_t> waveformTaskNs{};

WaveformReadResult readWaveform(const IIqDataSource& source, SampleRange range, std::size_t points,
                                std::stop_token stop) {
    const auto start = std::chrono::steady_clock::now();
    auto result = readWaveformForProbe(source, range, points, stop);
    waveformTaskNs +=
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start)
            .count();
    return result;
}

} // namespace iqscope::io

namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Waveform = iqscope::app::WaveformPrototype;
using iqscope::io::SampleRange;

double ms(Clock::duration duration) { return std::chrono::duration<double, std::milli>(duration).count(); }

class MeasuredSource final : public iqscope::io::IIqDataSource {
  public:
    [[nodiscard]] iqscope::io::SourceSnapshot snapshot() const override { return source_->snapshot(); }

    [[nodiscard]] iqscope::io::ReadResult acquireSamples(SampleRange range,
                                                         std::stop_token stop) const override {
        const auto start = Clock::now();
        auto result = source_->acquireSamples(range, stop);
        sourceTime += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        samples += range.count();
        return result;
    }

    mutable std::atomic<std::uint64_t> samples{};
    mutable std::atomic<std::int64_t> sourceTime{};

  private:
    std::shared_ptr<const iqscope::io::IIqDataSource> source_ = iqscope::app::makePrototypeSignal(false);
};

class MeasuredApplication final : public QApplication {
  public:
    using QApplication::QApplication;

    bool notify(QObject* receiver, QEvent* event) override {
        if (receiver != plot || event->type() != QEvent::Paint) {
            return QApplication::notify(receiver, event);
        }
        const auto start = Clock::now();
        const bool delivered = QApplication::notify(receiver, event);
        const auto end = Clock::now();
        paints.push_back(ms(end - start));
        if (first < 0.0) {
            first = ms(end - input);
        }
        if (ready < 0.0 && waveform->viewReady() && waveform->visibleRange() == target) {
            ready = ms(end - input);
        }
        return delivered;
    }

    void begin(Waveform& view, QWidget& widget) {
        first = ready = -1.0;
        target = {};
        paints.clear();
        waveform = &view;
        plot = &widget;
        input = Clock::now();
    }

    QWidget* plot{};
    Waveform* waveform{};
    SampleRange target{};
    Clock::time_point input{};
    double first{-1.0};
    double ready{-1.0};
    std::vector<double> paints;
};

template <typename Ready> void waitFor(Ready ready, std::chrono::milliseconds settle = 0ms) {
    const auto deadline = Clock::now() + 10s;
    while (!ready()) {
        if (Clock::now() >= deadline) {
            throw std::runtime_error("Waveform event timed out");
        }
        QApplication::processEvents();
        std::this_thread::sleep_for(1ms);
    }
    const auto until = Clock::now() + settle;
    while (Clock::now() < until) {
        QApplication::processEvents();
        std::this_thread::sleep_for(1ms);
    }
}

enum class Gesture { Zoom, Pan };

struct Fixture {
    explicit Fixture(int steps) {
        plot = waveform.findChild<QWidget*>(QStringLiteral("waveformPlot"));
        zoomIn = waveform.findChild<QPushButton*>(QStringLiteral("waveformZoomIn"));
        for (auto* button : waveform.findChildren<QPushButton*>()) {
            if (button->text() == QStringLiteral("Fit time")) {
                fit = button;
            }
        }
        if (!plot || !zoomIn || !fit) {
            throw std::runtime_error("Waveform controls were not found");
        }
        waveform.resize(1900, 900);
        waveform.setSource(source);
        reset(steps);
        waveform.show();
        waitFor([&] { return waveform.viewReady(); }, 100ms);
        origin = waveform.visibleRange();
    }

    void reset(int steps) {
        fit->click();
        for (int step = 0; step < steps; ++step) {
            zoomIn->click();
        }
    }

    void act(Gesture gesture) {
        if (gesture == Gesture::Zoom) {
            zoomIn->click();
            return;
        }
        const auto start = plot->rect().center();
        const auto end = start - QPoint(640, 0);
        const auto send = [&](QEvent::Type type, QPoint pos, Qt::MouseButton button,
                              Qt::MouseButtons buttons) {
            QMouseEvent event(type, pos, plot->mapToGlobal(pos), button, buttons, Qt::NoModifier);
            QApplication::sendEvent(plot, &event);
        };
        send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        send(QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
    }

    SampleRange measure(MeasuredApplication& app, Gesture gesture, std::string_view temperature, int steps,
                        int iteration) {
        const auto before = waveform.visibleRange();
        const auto samplesBefore = source->samples.load();
        const auto readBefore = source->sourceTime.load();
        const auto tasksBefore = iqscope::io::waveformTaskNs.load();
        app.begin(waveform, *plot);
        act(gesture);
        const auto target = waveform.visibleRange();
        if (before == target) {
            throw std::runtime_error("Gesture did not change viewport");
        }
        app.target = target;
        waitFor([&] { return app.ready >= 0.0; });
        app.plot = nullptr;
        const auto samples = source->samples.load() - samplesBefore;
        const auto readMs = static_cast<double>(source->sourceTime.load() - readBefore) / 1e6;
        const auto taskMs = static_cast<double>(iqscope::io::waveformTaskNs.load() - tasksBefore) / 1e6;
        const auto count = app.paints.size();
        std::ranges::sort(app.paints);
        std::cout << (gesture == Gesture::Zoom ? "zoom" : "pan") << ',' << temperature << ',' << steps << ','
                  << iteration << ',' << before.count() << ',' << target.count() << ',' << target.first.value
                  << ',' << plot->width() << ',' << plot->height() << ',' << count << ',' << app.first << ','
                  << app.ready << ',' << app.paints[(count - 1) / 2] << ',' << app.paints.back() << ','
                  << samples << ',' << readMs << ',' << taskMs << '\n';
        return target;
    }

    Waveform waveform{nullptr};
    std::shared_ptr<MeasuredSource> source = std::make_shared<MeasuredSource>();
    QWidget* plot{};
    QPushButton* zoomIn{};
    QPushButton* fit{};
    SampleRange origin{};
};

} // namespace

int main(int argc, char** argv) {
    try {
        MeasuredApplication app(argc, argv);
        const int repetitions = argc == 2 ? std::stoi(argv[1]) : 12;
        if (repetitions < 1 || repetitions > 100) {
            throw std::invalid_argument("Repetitions must be 1–100");
        }
        std::cout << "gesture,cache,setup_zoom_steps,trial,before_samples,after_samples,after_first,"
                     "plot_width,plot_height,paint_count,first_paint_ms,ready_paint_ms,paint_median_ms,"
                     "paint_max_ms,source_samples_requested,source_read_sum_ms,read_and_reduce_sum_ms\n"
                  << std::fixed << std::setprecision(4);
        for (const int steps : {6, 8, 11}) {
            for (const auto gesture : {Gesture::Zoom, Gesture::Pan}) {
                for (int trial = 1; trial <= repetitions; ++trial) {
                    Fixture fixture(steps);
                    const auto coldTarget = fixture.measure(app, gesture, "cold", steps, trial);
                    waitFor([] { return true; }, 100ms);
                    fixture.reset(steps);
                    waitFor([&] { return fixture.waveform.viewReady(); }, 100ms);
                    if (fixture.waveform.visibleRange() != fixture.origin) {
                        throw std::runtime_error("Cold and warm actions do not share a starting viewport");
                    }
                    const auto warmTarget = fixture.measure(app, gesture, "warm", steps, trial);
                    if (coldTarget != warmTarget) {
                        throw std::runtime_error("Cold and warm actions do not reach the same viewport");
                    }
                }
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
