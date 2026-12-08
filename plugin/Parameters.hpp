#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace monolizer::plugin {

// Hosts store these IDs in sessions. Do not rename, reorder, or remove an
// entry. Add new parameters at the end.
enum ParameterId : std::uint32_t {
    kParameterFrequency = 0,
    kParameterKnee,
    kParameterMono,
    kParameterMonitor,
    kParameterGain,
    kParameterBypass,
    kParameterSource,
    kParameterLowGain,
    kParameterHighWidth,
    kParameterAutoFrequency,
    kParameterPhase,
    kParameterCount
};

struct ParameterSpec {
    const char* name;
    const char* symbol;
    const char* unit;
    float minimum;
    float maximum;
    float defaultValue;
    bool integer;
    bool logarithmic;
    bool automatable;
};

inline constexpr std::array<ParameterSpec, kParameterCount> kParameterSpecs{{
    {"Frequency", "frequency", "Hz", 20.0f, 1000.0f, 120.0f, false, true, true},
    {"Knee", "knee", "", 0.0f, 1.0f, 0.5f, false, false, true},
    {"Mono", "mono", "%", 0.0f, 100.0f, 100.0f, false, false, true},
    {"Monitor", "monitor", "", 0.0f, 1.0f, 0.0f, true, false, false},
    {"Output Gain", "gain", "dB", -24.0f, 24.0f, 0.0f, false, false, true},
    // The name and the symbol of Bypass are the ones the plugin framework
    // gives to the parameter with the bypass designation.
    {"Bypass", "dpf_bypass", "", 0.0f, 1.0f, 0.0f, true, false, true},
    {"Source", "source", "", 0.0f, 2.0f, 0.0f, true, false, true},
    {"Low Gain", "low_gain", "dB", -12.0f, 12.0f, 0.0f, false, false, true},
    {"High Width", "high_width", "%", 0.0f, 200.0f, 100.0f, false, false, true},
    {"Auto Frequency", "auto_frequency", "", 0.0f, 1.0f, 0.0f, true, false,
     true},
    // A change of Phase changes the latency, so hosts must not automate it.
    {"Phase", "phase", "", 0.0f, 1.0f, 0.0f, true, false, false},
}};

// What the plugin sends to its output.
// - Output: the processed signal.
// - Removed: the side signal that the plugin took away.
enum Monitor : int { kMonitorOutput = 0, kMonitorRemoved };

inline constexpr std::array<const char*, 2> kMonitorNames{{
    "Output",
    "Removed",
}};

// Where the mono low end comes from.
// - Sum: left plus right. A low signal that is out of phase between the
//   channels cancels.
// - Left, Right: one channel. Nothing cancels, and the low end of the other
//   channel is dropped.
enum Source : int { kSourceSum = 0, kSourceLeft, kSourceRight };

inline constexpr std::array<const char*, 3> kSourceNames{{
    "Sum",
    "Left",
    "Right",
}};

// - Minimum: no latency. All frequencies keep their level, but their phase
//   turns around the crossover frequency.
// - Linear: no phase shift. The plugin reports a latency to the host.
enum Phase : int { kPhaseMinimum = 0, kPhaseLinear };

inline constexpr std::array<const char*, 2> kPhaseNames{{
    "Minimum",
    "Linear",
}};

inline constexpr std::array<const char*, 2> kSwitchNames{{
    "Off",
    "On",
}};

inline float clampParameter(const std::uint32_t index,
                            const float value) noexcept {
    if (index >= kParameterCount)
        return 0.0f;
    const ParameterSpec& spec = kParameterSpecs[index];
    if (!std::isfinite(value))
        return spec.defaultValue;
    const float clamped = std::clamp(value, spec.minimum, spec.maximum);
    return spec.integer ? std::round(clamped) : clamped;
}

// The position of a value on its control, 0 to 1. Frequency has a
// logarithmic scale.
inline float normaliseParameter(const std::uint32_t index,
                                const float value) noexcept {
    if (index >= kParameterCount)
        return 0.0f;
    const ParameterSpec& spec = kParameterSpecs[index];
    const float clamped = clampParameter(index, value);
    if (spec.logarithmic)
        return std::log(clamped / spec.minimum) /
               std::log(spec.maximum / spec.minimum);
    return (clamped - spec.minimum) / (spec.maximum - spec.minimum);
}

inline float denormaliseParameter(const std::uint32_t index,
                                  const float position) noexcept {
    if (index >= kParameterCount)
        return 0.0f;
    const ParameterSpec& spec = kParameterSpecs[index];
    const float limited =
        std::isfinite(position) ? std::clamp(position, 0.0f, 1.0f) : 0.0f;
    const float value =
        spec.logarithmic
            ? spec.minimum * std::pow(spec.maximum / spec.minimum, limited)
            : spec.minimum + (spec.maximum - spec.minimum) * limited;
    return clampParameter(index, value);
}

// Factory programs. Each program sets every parameter. Add new programs at
// the end: hosts store the program number.
struct Program {
    const char* name;
    std::array<float, kParameterCount> values;
};

inline constexpr std::array<Program, 5> kPrograms{{
    //                 freq    knee  mono    mon   gain  byp   src   low   high    auto  phase
    {"Default",       {120.0f, 0.5f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f}},
    {"Kick and Bass", {100.0f, 0.3f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f}},
    {"Vinyl Safe",    {300.0f, 0.6f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f}},
    {"Club Master",   {150.0f, 0.15f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 1.0f}},
    {"Follow the Bass", {120.0f, 0.4f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f}},
}};

} // namespace monolizer::plugin
