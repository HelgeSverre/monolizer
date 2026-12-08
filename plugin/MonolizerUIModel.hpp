#pragma once

// Geometry and text of the editor. Drawing and hit tests call the same
// functions, and tests/ui_model_test.cpp checks them without a window.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "Parameters.hpp"
#include "ui/UIInteraction.hpp"

namespace monolizer::ui {

using Rect = monolizer::ui::shared::Rect;
using namespace monolizer::plugin;

// From top to bottom: the header with the product name, the visualizer, a
// row of three knobs, a row of options, and the footer line.
inline constexpr float kWidth = 660.0f;
inline constexpr float kHeight = 722.0f;
inline constexpr float kPadding = 30.0f;
inline constexpr float kLogoY = 48.0f;
inline constexpr float kVisualizerY = 87.0f;
inline constexpr float kVisualizerHeight = 300.0f;
inline constexpr float kControlsY = kVisualizerY + kVisualizerHeight + 20.0f;
inline constexpr float kKnobRadius = 50.0f;
inline constexpr float kControlsHeight = 151.0f;
inline constexpr float kOptionsY = kControlsY + kControlsHeight + 22.0f;
inline constexpr float kOptionsHeight = 86.0f;
inline constexpr float kFooterY = kOptionsY + kOptionsHeight + 24.0f;

inline constexpr Rect visualizerRect() noexcept {
    return {kPadding, kVisualizerY, kWidth - 2.0f * kPadding,
            kVisualizerHeight};
}

inline constexpr Rect controlsRect() noexcept {
    return {kPadding, kControlsY, kWidth - 2.0f * kPadding, kControlsHeight};
}

inline constexpr Rect optionsRect() noexcept {
    return {kPadding, kOptionsY, kWidth - 2.0f * kPadding, kOptionsHeight};
}

// The header: Bypass and the program at the left, the editor size at the
// right. The product name is in the centre.
inline constexpr Rect bypassRect() noexcept {
    return {kPadding, kLogoY - 14.0f, 28.0f, 28.0f};
}
inline constexpr Rect programRect() noexcept {
    return {kPadding + 40.0f, kLogoY - 13.0f, 136.0f, 26.0f};
}
inline constexpr Rect scaleRect() noexcept {
    return {kWidth - kPadding - 58.0f, kLogoY - 13.0f, 58.0f, 26.0f};
}

// The large knobs, from left to right.
inline constexpr std::size_t kKnobCount = 3;
inline constexpr std::array<std::uint32_t, kKnobCount> kKnobParameters{{
    kParameterFrequency,
    kParameterKnee,
    kParameterMono,
}};
inline constexpr std::array<const char*, kKnobCount> kKnobCaptions{{
    "FREQ",
    "KNEE",
    "MIX",
}};

// The small knobs at the two ends of the options row.
inline constexpr std::size_t kMiniCount = 2;
inline constexpr float kMiniRadius = 22.0f;
inline constexpr std::array<std::uint32_t, kMiniCount> kMiniParameters{{
    kParameterLowGain,
    kParameterHighWidth,
}};
inline constexpr std::array<const char*, kMiniCount> kMiniCaptions{{
    "LOW GAIN",
    "HIGH WIDTH",
}};

// The buttons between the small knobs. A click selects the next value.
inline constexpr std::size_t kPillCount = 4;
inline constexpr std::array<std::uint32_t, kPillCount> kPillParameters{{
    kParameterAutoFrequency,
    kParameterSource,
    kParameterPhase,
    kParameterMonitor,
}};
inline constexpr std::array<const char*, kPillCount> kPillCaptions{{
    "AUTO FREQ",
    "SOURCE",
    "PHASE",
    "LISTEN",
}};

// The position of a parameter in the row of large knobs, or -1.
inline constexpr int knobSlot(const std::uint32_t index) noexcept {
    for (std::size_t slot = 0; slot < kKnobCount; ++slot) {
        if (kKnobParameters[slot] == index)
            return static_cast<int>(slot);
    }
    return -1;
}

inline constexpr int miniSlot(const std::uint32_t index) noexcept {
    for (std::size_t slot = 0; slot < kMiniCount; ++slot) {
        if (kMiniParameters[slot] == index)
            return static_cast<int>(slot);
    }
    return -1;
}

inline constexpr int pillSlot(const std::uint32_t index) noexcept {
    for (std::size_t slot = 0; slot < kPillCount; ++slot) {
        if (kPillParameters[slot] == index)
            return static_cast<int>(slot);
    }
    return -1;
}

// The large knobs share the row in equal parts.
inline constexpr float knobCentreX(const std::size_t slot) noexcept {
    const Rect row = controlsRect();
    return row.x + row.width * (static_cast<float>(slot) + 0.5f) /
                       static_cast<float>(kKnobCount);
}

inline constexpr float knobCentreY() noexcept {
    return kControlsY + kKnobRadius;
}

inline constexpr float captionY() noexcept {
    return kControlsY + 2.0f * kKnobRadius + 20.0f;
}

inline constexpr float valueY() noexcept { return captionY() + 22.0f; }

// The area of one large knob with its caption and value. A scroll or a
// hover in it belongs to the knob.
inline constexpr Rect knobRect(const std::size_t slot) noexcept {
    const float half = kKnobRadius + 16.0f;
    return {knobCentreX(slot) - half, kControlsY - 6.0f, 2.0f * half,
            kControlsHeight + 8.0f};
}

// The options row.
inline constexpr float kMiniHalfWidth = 45.0f;
inline constexpr float miniCentreX(const std::size_t slot) noexcept {
    return slot == 0 ? kPadding + kMiniHalfWidth
                     : kWidth - kPadding - kMiniHalfWidth;
}
inline constexpr float miniCentreY() noexcept {
    return kOptionsY + kMiniRadius + 2.0f;
}
inline constexpr float optionCaptionY() noexcept { return kOptionsY + 60.0f; }
inline constexpr float optionValueY() noexcept { return kOptionsY + 76.0f; }

inline constexpr Rect miniRect(const std::size_t slot) noexcept {
    return {miniCentreX(slot) - kMiniHalfWidth, kOptionsY - 4.0f,
            2.0f * kMiniHalfWidth, kOptionsHeight + 4.0f};
}

inline constexpr float kPillWidth = 91.0f;
inline constexpr float kPillGap = 12.0f;
inline constexpr Rect pillRect(const std::size_t slot) noexcept {
    const float total =
        kPillCount * kPillWidth + (kPillCount - 1) * kPillGap;
    return {(kWidth - total) * 0.5f +
                static_cast<float>(slot) * (kPillWidth + kPillGap),
            kOptionsY + 6.0f, kPillWidth, 36.0f};
}

// The text of the value under a knob. A double click on it starts typing.
inline constexpr Rect valueRect(const std::uint32_t index) noexcept {
    const int knob = knobSlot(index);
    if (knob >= 0)
        return {knobCentreX(static_cast<std::size_t>(knob)) - 46.0f,
                valueY() - 11.0f, 92.0f, 22.0f};
    const int mini = miniSlot(index);
    if (mini >= 0)
        return {miniCentreX(static_cast<std::size_t>(mini)) - 40.0f,
                optionValueY() - 9.0f, 80.0f, 18.0f};
    return {0.0f, 0.0f, 0.0f, 0.0f};
}

// The knob parameter at a point, or -1. The area includes the caption and
// the value.
inline constexpr int parameterAt(const double x, const double y) noexcept {
    for (std::size_t slot = 0; slot < kKnobCount; ++slot) {
        if (knobRect(slot).contains(x, y))
            return static_cast<int>(kKnobParameters[slot]);
    }
    for (std::size_t slot = 0; slot < kMiniCount; ++slot) {
        if (miniRect(slot).contains(x, y))
            return static_cast<int>(kMiniParameters[slot]);
    }
    return -1;
}

// What a point of the editor belongs to.
enum class Target {
    None,
    Knob,       // a knob or its caption: drag
    Value,      // the value text of a knob: a double click starts typing
    Pill,       // a button of the options row
    Bypass,
    Program,
    Scale,
    Visualizer, // drag: Frequency and Mono
};

struct Hit {
    Target target;
    int parameter; // for Knob, Value and Pill; -1 otherwise
};

inline constexpr Hit hitTest(const double x, const double y) noexcept {
    if (bypassRect().contains(x, y))
        return {Target::Bypass, static_cast<int>(kParameterBypass)};
    if (programRect().contains(x, y))
        return {Target::Program, -1};
    if (scaleRect().contains(x, y))
        return {Target::Scale, -1};
    if (visualizerRect().contains(x, y))
        return {Target::Visualizer, -1};
    for (std::size_t slot = 0; slot < kPillCount; ++slot) {
        if (pillRect(slot).contains(x, y))
            return {Target::Pill, static_cast<int>(kPillParameters[slot])};
    }
    const int parameter = parameterAt(x, y);
    if (parameter < 0)
        return {Target::None, -1};
    if (valueRect(static_cast<std::uint32_t>(parameter)).contains(x, y))
        return {Target::Value, parameter};
    return {Target::Knob, parameter};
}

// The value after a click on a button: the next one, and the first after
// the last.
inline float nextChoice(const std::uint32_t index,
                        const float value) noexcept {
    if (index >= kParameterCount)
        return 0.0f;
    const ParameterSpec& spec = kParameterSpecs[index];
    const float next = clampParameter(index, value) + 1.0f;
    return next > spec.maximum ? spec.minimum : next;
}

// The editor sizes in percent.
inline constexpr std::array<int, 3> kScaleSteps{{100, 150, 200}};

inline constexpr int validScale(const int percent) noexcept {
    return percent >= 200 ? 200 : percent >= 150 ? 150 : 100;
}

inline constexpr int nextScale(const int percent) noexcept {
    const int valid = validScale(percent);
    return valid == 100 ? 150 : valid == 150 ? 200 : 100;
}

// A drag in the visualizer. 150 units upward is the whole range of Mono.
inline constexpr double kVisualizerDragHeight = 150.0;

inline float dragMono(const float start, const double dy) noexcept {
    return clampParameter(
        kParameterMono,
        start - static_cast<float>(dy / kVisualizerDragHeight) * 100.0f);
}

// The text of a parameter value, as the editor shows it.
inline void formatValue(const std::uint32_t index, const float parameter,
                        char* const result, const std::size_t size) noexcept {
    const float value = clampParameter(index, parameter);
    const auto choice = static_cast<std::size_t>(value);
    switch (index) {
    case kParameterFrequency:
        std::snprintf(result, size, "%.0f Hz", static_cast<double>(value));
        break;
    case kParameterKnee:
        std::snprintf(result, size, "%.2f", static_cast<double>(value));
        break;
    case kParameterMono:
    case kParameterHighWidth:
        std::snprintf(result, size, "%.0f%%", static_cast<double>(value));
        break;
    case kParameterMonitor:
        std::snprintf(result, size, "%s", kMonitorNames[choice]);
        break;
    case kParameterSource:
        std::snprintf(result, size, "%s", kSourceNames[choice]);
        break;
    case kParameterPhase:
        std::snprintf(result, size, "%s", kPhaseNames[choice]);
        break;
    case kParameterBypass:
    case kParameterAutoFrequency:
        std::snprintf(result, size, "%s", kSwitchNames[choice]);
        break;
    case kParameterGain:
    case kParameterLowGain:
        // Zero has no sign.
        if (value > -0.05f && value < 0.05f)
            std::snprintf(result, size, "0.0 dB");
        else
            std::snprintf(result, size, "%+.1f dB",
                          static_cast<double>(value));
        break;
    default:
        if (size > 0)
            result[0] = '\0';
        break;
    }
}

// Read a typed value: a number with a point or a comma, then an optional
// unit. "k" multiplies by 1000, so "1.2k" is 1200. Returns false when the
// text has no number. The result is inside the range of the parameter.
inline bool parseValue(const std::uint32_t index, const char* const text,
                       float& result) noexcept {
    if (index >= kParameterCount || text == nullptr)
        return false;
    char buffer[32]{};
    std::size_t length = 0;
    for (const char* c = text; *c != '\0' && length + 1 < sizeof(buffer); ++c)
        buffer[length++] = *c == ',' ? '.' : *c;
    char* end = nullptr;
    const double number = std::strtod(buffer, &end);
    if (end == buffer || !std::isfinite(number))
        return false;
    while (*end == ' ')
        ++end;
    const double scale = (*end == 'k' || *end == 'K') ? 1000.0 : 1.0;
    result = clampParameter(index, static_cast<float>(number * scale));
    return true;
}

// The characters that the value entry accepts.
inline constexpr bool entryCharacter(const unsigned character) noexcept {
    return (character >= '0' && character <= '9') || character == '.' ||
           character == ',' || character == '-' || character == '+' ||
           character == 'k' || character == 'K';
}

// The footer text for a latency.
inline void formatLatency(const std::uint32_t samples, const double sampleRate,
                          char* const result, const std::size_t size) noexcept {
    const double milliseconds =
        sampleRate > 0.0 ? 1000.0 * samples / sampleRate : 0.0;
    std::snprintf(result, size, "Linear phase - latency %.0f ms",
                  milliseconds);
}

} // namespace monolizer::ui
