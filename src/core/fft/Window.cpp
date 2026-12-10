#include "iqscope/fft/Window.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace iqscope::fft {
namespace {

using Terms = std::array<double, 4>;

Terms cosineTerms(WindowType type) {
    switch (type) {
    case WindowType::Rectangular:
        return {1.0, 0.0, 0.0, 0.0};
    case WindowType::Hann:
        return {0.5, -0.5, 0.0, 0.0};
    case WindowType::Hamming:
        return {0.54, -0.46, 0.0, 0.0};
    case WindowType::Blackman:
        return {0.42, -0.5, 0.08, 0.0};
    case WindowType::BlackmanHarris:
        return {0.35875, -0.48829, 0.14128, -0.01168};
    }
    throw std::invalid_argument("Unknown window type");
}

float coefficient(const Terms& terms, double angle) {
    double value = terms[0];
    for (std::size_t i = 1; i < terms.size(); ++i) {
        if (terms[i] != 0.0) {
            value += terms[i] * std::cos(static_cast<double>(i) * angle);
        }
    }
    // The supported windows are nonnegative; remove negative roundoff at zero.
    return static_cast<float>(std::max(0.0, value));
}

} // namespace

Window::Window(WindowType type, std::size_t windowSize, std::size_t coefficientBudgetBytes) : type_(type) {
    const auto terms = cosineTerms(type);
    if (windowSize == 0) {
        throw std::invalid_argument("Window size must be positive");
    }
    if (windowSize > coefficientBudgetBytes / sizeof(float)) {
        throw std::length_error("Window coefficients exceed budget");
    }
    coefficients_.resize(windowSize);
    const double size = static_cast<double>(windowSize);
    for (std::size_t i = 0; i < windowSize; ++i) {
        const double angle = 2.0 * std::numbers::pi * static_cast<double>(i) / size;
        const float weight = windowSize == 1 ? 1.0F : coefficient(terms, angle);
        coefficients_[i] = weight;
        const double actual = static_cast<double>(weight);
        metrics_.sum += actual;
        metrics_.sumSquares += actual * actual;
    }
    if (!(metrics_.sum > 0.0 && metrics_.sumSquares > 0.0)) {
        throw std::domain_error("Degenerate window normalization");
    }
    metrics_.coherentGain = metrics_.sum / size;
    metrics_.enbwBins = size * metrics_.sumSquares / (metrics_.sum * metrics_.sum);
}

WindowType Window::type() const noexcept { return type_; }

std::span<const float> Window::coefficients() const noexcept { return coefficients_; }

const WindowMetrics& Window::metrics() const noexcept { return metrics_; }

} // namespace iqscope::fft
