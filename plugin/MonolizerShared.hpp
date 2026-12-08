#pragma once

// What the processor shows to the editor. The editor reads these values
// directly from the plugin instance. A host that runs the editor in another
// process gives no instance, and the editor then shows no measurements.

#include <array>
#include <atomic>
#include <cstdint>

#include "DistrhoPlugin.hpp"

#include "analyzer.h"

namespace monolizer::plugin {

struct MeterData {
    using Bands = std::array<std::atomic<float>, dsp::kBandCount>;
    Bands level{};    // output level of each band, RMS
    Bands widthIn{};  // stereo width of the input, 0 to 1
    Bands widthOut{}; // stereo width of the output, 0 to 1
    std::atomic<float> correlationIn{1.0f};
    std::atomic<float> correlationOut{1.0f};
    std::atomic<float> peak{0.0f};
    // The crossover frequency in use, in Hz.
    std::atomic<float> frequency{120.0f};
    // The latency in samples.
    std::atomic<std::uint32_t> latency{0};
    // The editor adds 1 on each timer call. The processor measures only
    // while this number changes.
    std::atomic<std::uint32_t> heartbeat{0};
};

class MonolizerPluginBase : public DISTRHO_NAMESPACE::Plugin {
public:
    using Plugin::Plugin;
    MeterData meters;
};

// The key of the state that holds the editor size in percent.
inline constexpr const char* kStateUiScale = "ui_scale";

} // namespace monolizer::plugin
