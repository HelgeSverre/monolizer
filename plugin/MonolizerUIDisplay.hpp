#pragma once

// Data of the visualizer: the stereo width of the output at each frequency,
// and the shape that shows it. The width uses the response function of the
// crossover, and tests/ui_display_test.cpp compares it with the processor.

#include <algorithm>
#include <cmath>

#include "Parameters.hpp"
#include "analyzer.h"
#include "width_filter.h"

namespace monolizer::ui::display {

// The frequency axis of the visualizer. It ends at 5 kHz: the crossover
// frequency is at most 1 kHz, and the output above it does not change.
inline constexpr double kMinimumFrequency = 20.0;
inline constexpr double kMaximumFrequency = 5000.0;

// The frequency at a position along the axis, 0 to 1. The scale is
// logarithmic.
inline double frequencyAt(const double position) noexcept {
    return kMinimumFrequency *
           std::pow(kMaximumFrequency / kMinimumFrequency,
                    std::clamp(position, 0.0, 1.0));
}

inline double positionOf(const double frequency) noexcept {
    return std::log(std::clamp(frequency, kMinimumFrequency,
                               kMaximumFrequency) /
                    kMinimumFrequency) /
           std::log(kMaximumFrequency / kMinimumFrequency);
}

// What the editor needs to know about the processor settings.
struct Settings {
    double cutoff = 120.0;    // Hz
    double knee = 0.5;        // the Knee parameter
    double mono = 100.0;      // percent
    double lowGain = 0.0;     // dB
    double highWidth = 100.0; // percent
};

inline dsp::WidthSettings widthSettings(const Settings& settings) noexcept {
    return {std::clamp(settings.mono, 0.0, 100.0) / 100.0,
            std::pow(10.0, settings.lowGain / 20.0),
            std::clamp(settings.highWidth, 0.0, 200.0) / 100.0};
}

// The gain of the side signal relative to the mid signal. 1 is the stereo
// width of the input and 0 is mono. High Width above 100 % gives more
// than 1.
inline double stereoWidth(const double frequency, const Settings& settings,
                          const double sampleRate) noexcept {
    return dsp::relativeWidth(
        frequency, dsp::tune(settings.cutoff, settings.knee, sampleRate),
        widthSettings(settings), sampleRate);
}

// The visualizer draws a body of revolution along the frequency axis, low
// frequencies at the left. Its radius is the stereo width: a thin tube where
// the output is mono, and the full radius where the stereo image is
// unchanged. The tube keeps a small radius at 0 % so it stays visible.
inline constexpr double kTubeRadius = 0.07;
// A width above 100 % grows the radius by this share of the excess, so a
// width of 200 % still fits the window.
inline constexpr double kExcessShare = 0.15;

// The radius of the body for a stereo width. 1 is the radius for 100 %.
inline double radiusForWidth(const double width) noexcept {
    const double limited = std::clamp(width, 0.0, 2.0);
    const double shown =
        limited <= 1.0 ? limited : 1.0 + kExcessShare * (limited - 1.0);
    return kTubeRadius + (1.0 - kTubeRadius) * shown;
}

// The radius at a position along the axis, 0 to 1, for the corner
// frequencies in `tuning`.
inline double bodyRadius(const double position, const dsp::Tuning& tuning,
                         const dsp::WidthSettings& settings,
                         const double sampleRate) noexcept {
    return radiusForWidth(dsp::relativeWidth(frequencyAt(position), tuning,
                                             settings, sampleRate));
}

// The same for the settings.
inline double bodyRadius(const double position, const Settings& settings,
                         const double sampleRate) noexcept {
    return radiusForWidth(
        stereoWidth(frequencyAt(position), settings, sampleRate));
}

// The measured bands. `position` is 0 to 1 along the axis. The result is
// the value between the two nearest band centres.
template <typename Values>
inline double bandValueAt(const double position,
                          const Values& values) noexcept {
    // Band k has its centre at 20 Hz * 2^((k + 0.5) / 2).
    const double band =
        2.0 * std::log2(frequencyAt(position) / dsp::kLowestBandEdge) - 0.5;
    const double limited =
        std::clamp(band, 0.0, static_cast<double>(dsp::kBandCount - 1));
    const auto low = std::min(static_cast<std::size_t>(limited),
                              dsp::kBandCount - 2);
    const double share = limited - static_cast<double>(low);
    return static_cast<double>(values[low]) +
           (static_cast<double>(values[low + 1]) -
            static_cast<double>(values[low])) *
               share;
}

// How bright a band is drawn for its level: 0 at -60 dB and below, 1 at
// -12 dB and above.
inline double brightness(const double level) noexcept {
    if (!(level > 1e-6))
        return 0.0;
    return std::clamp((20.0 * std::log10(level) + 60.0) / 48.0, 0.0, 1.0);
}

// The level below which the editor treats the signal as silence: -66 dB.
inline constexpr double kSilence = 0.0005;

// The view of the body: turned so the wide end is nearer to the viewer, and
// seen a little from above, with perspective.
inline constexpr double kHalfLength = 1.0;  // the axis runs from -1 to 1
inline constexpr double kFullRadius = 0.40; // in units of the half length
inline constexpr double kYaw = 0.42;        // radians
inline constexpr double kPitch = 0.24;      // radians
inline constexpr double kCameraDistance = 4.2;

struct Projected {
    double x;     // to the right, in units of the half length
    double y;     // downward
    double depth; // larger is nearer to the viewer
};

// A point of the body. `position` is 0 to 1 along the axis, `radius` is in
// units of the full radius, and `angle` goes around the axis.
inline Projected project(const double position, const double radius,
                         const double angle) noexcept {
    const double x = (2.0 * position - 1.0) * kHalfLength;
    const double y = radius * kFullRadius * std::cos(angle);
    const double z = radius * kFullRadius * std::sin(angle);
    const double turnedX = x * std::cos(kYaw) - z * std::sin(kYaw);
    const double turnedZ = x * std::sin(kYaw) + z * std::cos(kYaw);
    const double tiltedY = y * std::cos(kPitch) - turnedZ * std::sin(kPitch);
    const double depth = y * std::sin(kPitch) + turnedZ * std::cos(kPitch);
    const double scale = kCameraDistance / (kCameraDistance - depth);
    return {turnedX * scale, -tiltedY * scale, depth};
}

// The length of the frequency axis on the screen, in the units of
// project(). A drag in the visualizer uses it, so the crossover ring
// follows the pointer.
inline double axisLength() noexcept {
    return project(1.0, 0.0, 0.0).x - project(0.0, 0.0, 0.0).x;
}

// The crossover frequency after a horizontal drag of `distance`, in the
// units of project().
inline double dragFrequency(const double start,
                            const double distance) noexcept {
    return start * std::pow(kMaximumFrequency / kMinimumFrequency,
                            distance / axisLength());
}

} // namespace monolizer::ui::display
