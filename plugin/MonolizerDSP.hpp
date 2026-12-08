#pragma once

// The Monolizer processor.
//
// The input is split into mid, (left + right) / 2, and side,
// (left - right) / 2. Each is split into a low part and a high part at the
// crossover frequency. The output is built from the parts:
//
//     mid  = mid high + Low Gain * (mid low + source * Mono * side low)
//     side = High Width * side high + Low Gain * (1 - Mono) * side low
//
// `source` is 0 for Sum, +1 for Left and -1 for Right. At Mono 100 % the
// output far below the crossover frequency is mono.
//
// Phase selects how the parts are made:
// - Minimum: the filter in dsp/width_filter.h. No latency. The whole signal
//   gets the phase shift of an allpass filter.
// - Linear: the FIR filter in dsp/linear_phase.h. No phase shift, and a
//   latency of latency() samples. With Mono at 0 % and the other controls at
//   their defaults, the output is the delayed input, bit for bit.
//
// Bypass keeps the allpass or the delay in the signal, so a change of Bypass
// does not click and does not move the signal in time.
//
// setSampleRate() allocates. The other functions do not allocate, lock, or
// call the system.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "Parameters.hpp"
#include "analyzer.h"
#include "linear_phase.h"
#include "width_filter.h"

namespace monolizer::plugin {

struct StereoSample {
    double left;
    double right;
};

// Keep invalid or excessive output out of the host audio buffer.
inline float safeOutputSample(const double value) noexcept {
    if (!std::isfinite(value))
        return 0.0f;
    return static_cast<float>(std::clamp(value, -8.0, 8.0));
}

inline double decibelsToGain(const double decibels) noexcept {
    return std::pow(10.0, decibels / 20.0);
}

// The limits of the crossover frequency that Auto Frequency selects.
inline constexpr double kAutoMinimum = 40.0;
inline constexpr double kAutoMaximum = 500.0;
// The crossover frequency is this many times the centre of the lowest
// strong band, so that band is below the transition.
inline constexpr double kAutoFactor = 2.0;

class MonolizerDSP {
public:
    using Parameters = std::array<float, kParameterCount>;

    // Not for the audio thread: this allocates the linear-phase buffers.
    void setSampleRate(const double sampleRate) {
        sampleRate_ = sampleRate > 1000.0 ? sampleRate : 48000.0;
        // A parameter reaches 63 % of a new value in 20 ms.
        smoothing_ = 1.0 - std::exp(-1.0 / (0.020 * sampleRate_));
        const std::size_t length = dsp::kernelLengthFor(sampleRate_);
        kernel_.prepare(length);
        convolver_.prepare(length);
        linearLatency_ = static_cast<std::uint32_t>(convolver_.latency() +
                                                    kernel_.centre());
        delayLeft_.prepare(linearLatency_);
        delayRight_.prepare(linearLatency_);
        analyzer_.setSampleRate(sampleRate_);
        prepared_ = true;
    }

    // Clear the filters and jump to the given parameter values.
    void reset(const Parameters& parameters) noexcept {
        setParameters(parameters);
        autoFrequency_ = manualFrequency_;
        targetFrequency_ = manualFrequency_;
        frequency_ = targetFrequency_;
        knee_ = targetKnee_;
        mono_ = targetMono_;
        gain_ = targetGain_;
        lowGain_ = targetLowGain_;
        highWidth_ = targetHighWidth_;
        source_ = targetSource_;
        active_ = targetActive_;
        retune();
        clearSignal();
        designKernel();
        analyzer_.reset();
        measurements_ = {};
    }

    void setParameters(const Parameters& parameters) noexcept {
        const auto value = [&parameters](const std::uint32_t index) {
            return static_cast<double>(
                clampParameter(index, parameters[index]));
        };
        manualFrequency_ = value(kParameterFrequency);
        targetKnee_ = value(kParameterKnee);
        targetMono_ = value(kParameterMono) / 100.0;
        targetGain_ = decibelsToGain(value(kParameterGain));
        targetLowGain_ = decibelsToGain(value(kParameterLowGain));
        targetHighWidth_ = value(kParameterHighWidth) / 100.0;
        targetActive_ = value(kParameterBypass) >= 0.5 ? 0.0 : 1.0;
        monitor_ = static_cast<int>(value(kParameterMonitor));
        const int source = static_cast<int>(value(kParameterSource));
        targetSource_ =
            source == kSourceLeft ? 1.0 : source == kSourceRight ? -1.0 : 0.0;
        autoOn_ = value(kParameterAutoFrequency) >= 0.5;
        const bool linear =
            prepared_ && static_cast<int>(value(kParameterPhase)) == kPhaseLinear;
        if (linear != linear_) {
            // The two modes do not share a state. Start the new one empty.
            linear_ = linear;
            clearSignal();
            kernelDirty_ = true;
        }
    }

    // The editor needs the measurements only while it is open.
    void setAnalysis(const bool wanted) noexcept { analysisWanted_ = wanted; }

    // The delay of the output in samples.
    std::uint32_t latency() const noexcept {
        return linear_ ? linearLatency_ : 0;
    }

    // The crossover frequency in use. It differs from the Frequency
    // parameter while Auto Frequency is on.
    double frequency() const noexcept { return frequency_; }

    const dsp::Measurements& measurements() const noexcept {
        return measurements_;
    }

    // Call once for each block, before process(). The crossover frequency
    // and the knee move in steps of one block, so the corner frequencies are
    // not computed for each sample.
    void beginBlock(const std::uint32_t frames) noexcept {
        const bool analyse = analysisWanted_ || autoOn_;
        if (analyse != analysing_) {
            analysing_ = analyse;
            analyzer_.reset();
        }
        if (analysing_) {
            analyzer_.endBlock();
            measurements_ = analyzer_.measurements();
        }

        if (autoOn_) {
            // Follow the lowest strong band with a time constant of 400 ms.
            // Hold the value when there is no signal.
            if (measurements_.lowestStrongBand > 0.0f) {
                const double wanted =
                    std::clamp(kAutoFactor * measurements_.lowestStrongBand,
                               kAutoMinimum, kAutoMaximum);
                const double blend =
                    1.0 - std::exp(-static_cast<double>(frames) /
                                   (0.400 * sampleRate_));
                autoFrequency_ *= std::pow(wanted / autoFrequency_, blend);
            }
            targetFrequency_ = autoFrequency_;
        } else {
            targetFrequency_ = manualFrequency_;
            autoFrequency_ = manualFrequency_;
        }

        if (frequency_ != targetFrequency_ || knee_ != targetKnee_) {
            const double blockSmoothing =
                1.0 - std::pow(1.0 - smoothing_, static_cast<double>(frames));
            // Frequency moves on a logarithmic scale: equal steps in pitch.
            frequency_ *=
                std::pow(targetFrequency_ / frequency_, blockSmoothing);
            if (std::abs(frequency_ - targetFrequency_) < 0.01)
                frequency_ = targetFrequency_;
            knee_ += (targetKnee_ - knee_) * blockSmoothing;
            if (std::abs(knee_ - targetKnee_) < 1e-4)
                knee_ = targetKnee_;
            retune();
            kernelDirty_ = true;
        }

        // The design of a new kernel costs time. Do it at most once for
        // each convolver block.
        sinceDesign_ += frames;
        if (linear_ && kernelDirty_ && sinceDesign_ >= convolver_.latency())
            designKernel();
    }

    StereoSample process(const StereoSample input) noexcept {
        step(mono_, targetMono_);
        step(gain_, targetGain_);
        step(lowGain_, targetLowGain_);
        step(highWidth_, targetHighWidth_);
        step(source_, targetSource_);
        step(active_, targetActive_);

        // A non-finite input must not stay in a filter or a delay.
        const double left = std::isfinite(input.left) ? input.left : 0.0;
        const double right = std::isfinite(input.right) ? input.right : 0.0;
        const double mid = 0.5 * (left + right);
        const double side = 0.5 * (left - right);

        // The base is the input with the allpass or the delay. The parts
        // are in phase with it.
        double baseLeft;
        double baseRight;
        double baseMid;
        double baseSide;
        double midLow;
        double sideLow;
        if (linear_) {
            const double signals[2] = {mid, side};
            double low[2];
            convolver_.process(signals, low);
            baseLeft = delayLeft_.process(left);
            baseRight = delayRight_.process(right);
            baseMid = 0.5 * (baseLeft + baseRight);
            baseSide = 0.5 * (baseLeft - baseRight);
            midLow = low[0];
            sideLow = low[1];
        } else {
            const dsp::SplitOutput m = midSplit_.process(mid, tuning_);
            const dsp::SplitOutput s = sideSplit_.process(side, tuning_);
            baseMid = m.full;
            baseSide = s.full;
            baseLeft = baseMid + baseSide;
            baseRight = baseMid - baseSide;
            midLow = m.full - m.high;
            sideLow = s.full - s.high;
        }
        const double sideHigh = baseSide - sideLow;

        // The output is the base plus a change of mid and a change of side.
        // Both changes are exactly 0 when the controls are neutral.
        const double removed = mono_ * sideLow;
        const double midChange =
            (lowGain_ - 1.0) * midLow + lowGain_ * source_ * removed;
        const double sideChange = (highWidth_ - 1.0) * sideHigh +
                                  (lowGain_ * (1.0 - mono_) - 1.0) * sideLow;

        double outLeft;
        double outRight;
        if (monitor_ == kMonitorRemoved) {
            outLeft = removed * gain_;
            outRight = -removed * gain_;
        } else {
            outLeft = (baseLeft + midChange + sideChange) * gain_;
            outRight = (baseRight + midChange - sideChange) * gain_;
        }
        if (active_ != 1.0) {
            outLeft = baseLeft + active_ * (outLeft - baseLeft);
            outRight = baseRight + active_ * (outRight - baseRight);
        }

        if (analysing_)
            analyzer_.process(baseMid, baseSide, 0.5 * (outLeft + outRight),
                              0.5 * (outLeft - outRight), crossover_);
        return {outLeft, outRight};
    }

private:
    // Move a value towards its target, and land on the target.
    void step(double& value, const double target) const noexcept {
        if (value == target)
            return;
        value += (target - value) * smoothing_;
        if (std::abs(value - target) < 1e-5)
            value = target;
    }

    void retune() noexcept {
        tuning_ = dsp::tune(frequency_, knee_, sampleRate_);
        crossover_ = dsp::prewarp(frequency_, sampleRate_);
    }

    void clearSignal() noexcept {
        midSplit_.reset();
        sideSplit_.reset();
        if (prepared_) {
            convolver_.reset();
            delayLeft_.reset();
            delayRight_.reset();
        }
    }

    void designKernel() noexcept {
        kernelDirty_ = false;
        sinceDesign_ = 0;
        if (!prepared_ || !linear_)
            return;
        kernel_.design(tuning_, sampleRate_);
        convolver_.setKernel(kernel_.taps());
    }

    double sampleRate_ = 48000.0;
    double smoothing_ = 1.0 - std::exp(-1.0 / (0.020 * 48000.0));
    bool prepared_ = false;

    double manualFrequency_ = kParameterSpecs[kParameterFrequency].defaultValue;
    double autoFrequency_ = manualFrequency_;
    double targetFrequency_ = manualFrequency_;
    double targetKnee_ = kParameterSpecs[kParameterKnee].defaultValue;
    double targetMono_ = 1.0;
    double targetGain_ = 1.0;
    double targetLowGain_ = 1.0;
    double targetHighWidth_ = 1.0;
    double targetSource_ = 0.0;
    double targetActive_ = 1.0;

    double frequency_ = targetFrequency_;
    double knee_ = targetKnee_;
    double mono_ = 1.0;
    double gain_ = 1.0;
    double lowGain_ = 1.0;
    double highWidth_ = 1.0;
    double source_ = 0.0;
    double active_ = 1.0;

    int monitor_ = kMonitorOutput;
    bool autoOn_ = false;
    bool linear_ = false;
    bool kernelDirty_ = false;
    bool analysisWanted_ = false;
    bool analysing_ = false;
    std::uint64_t sinceDesign_ = 0;
    std::uint32_t linearLatency_ = 0;

    dsp::Tuning tuning_ = dsp::tune(frequency_, knee_, sampleRate_);
    double crossover_ = dsp::prewarp(frequency_, sampleRate_);
    dsp::SplitFilter midSplit_;
    dsp::SplitFilter sideSplit_;
    dsp::LowKernel kernel_;
    dsp::PartitionedConvolver convolver_;
    dsp::Delay delayLeft_;
    dsp::Delay delayRight_;
    dsp::Analyzer analyzer_;
    dsp::Measurements measurements_;
};

} // namespace monolizer::plugin
