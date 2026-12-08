#pragma once

// The filter that splits one signal into a low part and a high part for the
// mono maker.
//
// The filter is a chain of four equal stages. Each stage has a corner
// frequency. It splits its input into a low band, the square of a one-pole
// lowpass, and a high band, the square of a one-pole highpass. The low band
// minus the high band is a first-order allpass.
//
// The filter gives two outputs:
// - `full`: the input through the allpass of every stage.
// - `high`: the input through the high band of every stage.
//
// The gain of `high` relative to `full` is a positive real number at every
// frequency:
//
//     highShare(f) = product over the stages of t^2 / (c^2 + t^2)
//
// with t = tan(pi f / rate) and c the same for the corner frequency of the
// stage. So `high` and the rest, `low = full - high`, are in phase with
// `full` at all frequencies, and the share rises from 0 at the bottom to 1
// at the top without a peak.
//
// Knee spreads the four corner frequencies. At Knee 0 they are equal and the
// transition is the steepest, 48 dB per octave far below the crossover
// frequency. At Knee 1 they cover four octaves. For every Knee value the
// corners are placed so that the share is 50 % at the crossover frequency.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace monolizer::dsp {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr std::size_t kStageCount = 4;
// The distance from the lowest to the highest corner at Knee 1.
inline constexpr double kMaximumSpreadOctaves = 4.0;

// tan(pi * frequency / sampleRate), with the frequency kept below Nyquist.
inline double prewarp(const double frequency, const double sampleRate) noexcept {
    const double limited = std::clamp(frequency, 1.0, sampleRate * 0.49);
    return std::tan(kPi * limited / sampleRate);
}

// The corner of each stage as tan(pi f / rate).
using Tuning = std::array<double, kStageCount>;

// The corner frequency of each stage, divided by the crossover frequency.
inline std::array<double, kStageCount> stageRatios(const double knee) noexcept {
    const double spread =
        std::clamp(knee, 0.0, 1.0) * kMaximumSpreadOctaves;
    std::array<double, kStageCount> shape{};
    for (std::size_t k = 0; k < kStageCount; ++k)
        shape[k] = std::pow(
            2.0, spread * (static_cast<double>(k) / (kStageCount - 1) - 0.5));
    // Find the common factor that gives a share of 50 % at the crossover
    // frequency. The share falls when the factor rises, so a bisection
    // finds it.
    double low = 0.0;
    double high = 1.0;
    for (int i = 0; i < 48; ++i) {
        const double factor = 0.5 * (low + high);
        double share = 1.0;
        for (const double ratio : shape)
            share /= 1.0 + factor * factor * ratio * ratio;
        if (share > 0.5)
            low = factor;
        else
            high = factor;
    }
    const double factor = 0.5 * (low + high);
    for (double& ratio : shape)
        ratio *= factor;
    return shape;
}

inline Tuning tune(const double cutoff, const double knee,
                   const double sampleRate) noexcept {
    const std::array<double, kStageCount> ratios = stageRatios(knee);
    // The ratios apply to the prewarped crossover frequency. The share at
    // the crossover frequency is then exact at every sample rate.
    const double centre = prewarp(cutoff, sampleRate);
    const double highest = std::tan(kPi * 0.49);
    Tuning tuning{};
    for (std::size_t k = 0; k < kStageCount; ++k)
        tuning[k] = std::min(centre * ratios[k], highest);
    return tuning;
}

// The gain of the high part relative to the full signal at `frequency`.
inline double highShare(const double frequency, const Tuning& tuning,
                        const double sampleRate) noexcept {
    const double t = prewarp(frequency, sampleRate);
    double share = 1.0;
    for (const double corner : tuning)
        share *= t * t / (corner * corner + t * t);
    return share;
}

// What the processor does with the two parts.
struct WidthSettings {
    double mono = 1.0;      // share of the low side signal that is removed
    double lowGain = 1.0;   // gain of the low part
    double highWidth = 1.0; // gain of the high side signal
};

// The gain of the side signal relative to the mid signal at `frequency`:
// the stereo width of the output, where 1 is the width of the input.
inline double relativeWidth(const double frequency, const Tuning& tuning,
                            const WidthSettings& settings,
                            const double sampleRate) noexcept {
    const double high = highShare(frequency, tuning, sampleRate);
    const double low = 1.0 - high;
    const double side = settings.highWidth * high +
                        settings.lowGain * (1.0 - settings.mono) * low;
    const double mid = high + settings.lowGain * low;
    return mid > 1e-12 ? side / mid : 0.0;
}

// A one-pole lowpass. `g` is the prewarped corner.
struct OnePole {
    double state = 0.0;

    double lowpass(const double input, const double g) noexcept {
        const double v = (input - state) * g / (1.0 + g);
        const double low = v + state;
        state = low + v;
        return low;
    }
};

struct SplitOutput {
    double full; // the input, allpassed
    double high; // the high part; the low part is full - high
};

class SplitFilter {
public:
    void reset() noexcept { *this = SplitFilter{}; }

    SplitOutput process(const double input, const Tuning& tuning) noexcept {
        double full = input;
        double high = input;
        for (std::size_t k = 0; k < kStageCount; ++k) {
            const double g = tuning[k];
            Stage& stage = stages_[k];
            // The allpass is twice the lowpass minus the input.
            full = 2.0 * stage.allpass.lowpass(full, g) - full;
            const double once = high - stage.first.lowpass(high, g);
            high = stage.second.lowpass(once, g) - once;
        }
        // A non-finite input must not stay in the filter state.
        if (!std::isfinite(full) || !std::isfinite(high)) {
            reset();
            return {0.0, 0.0};
        }
        return {full, high};
    }

private:
    struct Stage {
        OnePole allpass;
        OnePole first;
        OnePole second;
    };
    std::array<Stage, kStageCount> stages_{};
};

} // namespace monolizer::dsp
