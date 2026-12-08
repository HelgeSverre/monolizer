// The processor: mono below the crossover frequency, unchanged width above
// it, the Monitor signals, and the options.

#include <cmath>
#include <vector>

#include "MonolizerDSP.hpp"
#include "check.h"

using namespace monolizer::plugin;

namespace {

constexpr double kRate = 48000.0;
constexpr double kTwoPi = 6.283185307179586;

MonolizerDSP::Parameters defaults() {
    MonolizerDSP::Parameters parameters{};
    for (std::uint32_t i = 0; i < kParameterCount; ++i)
        parameters[i] = kParameterSpecs[i].defaultValue;
    return parameters;
}

struct Levels {
    double mid;
    double side;
};

// The steady-state mid and side amplitude of the output for a sine input
// with the given mid and side amplitude.
Levels measure(const MonolizerDSP::Parameters& parameters,
               const double frequency, const double mid, const double side) {
    MonolizerDSP dsp;
    dsp.setSampleRate(kRate);
    dsp.reset(parameters);
    // Use the RMS level times sqrt(2). A peak reading is wrong when the
    // sample rate is a whole multiple of the frequency.
    double midSquares = 0.0;
    double sideSquares = 0.0;
    const int settle = static_cast<int>(kRate);
    const int window = static_cast<int>(kRate * 0.5);
    for (int i = 0; i < settle + window; ++i) {
        if (i % 64 == 0)
            dsp.beginBlock(64);
        const double s = std::sin(kTwoPi * frequency * i / kRate);
        const StereoSample out = dsp.process({(mid + side) * s, (mid - side) * s});
        if (i < settle)
            continue;
        const double outMid = 0.5 * (out.left + out.right);
        const double outSide = 0.5 * (out.left - out.right);
        midSquares += outMid * outMid;
        sideSquares += outSide * outSide;
    }
    return {std::sqrt(2.0 * midSquares / window),
            std::sqrt(2.0 * sideSquares / window)};
}

std::vector<StereoSample> render(const MonolizerDSP::Parameters& parameters) {
    MonolizerDSP dsp;
    dsp.setSampleRate(kRate);
    dsp.reset(parameters);
    std::vector<StereoSample> out;
    for (int i = 0; i < 4800; ++i) {
        if (i % 32 == 0)
            dsp.beginBlock(32);
        out.push_back(dsp.process({0.4 * std::sin(kTwoPi * 70.0 * i / kRate) +
                                       0.2 * std::sin(kTwoPi * 900.0 * i / kRate),
                                   0.3 * std::cos(kTwoPi * 55.0 * i / kRate)}));
    }
    return out;
}

// Steady-state left and right amplitude for a sine input.
Levels channels(const MonolizerDSP::Parameters& parameters,
                const double frequency, const double left, const double right,
                const double rightPhase = 0.0) {
    MonolizerDSP dsp;
    dsp.setSampleRate(kRate);
    dsp.reset(parameters);
    double leftSquares = 0.0;
    double rightSquares = 0.0;
    const int settle = static_cast<int>(kRate);
    const int window = static_cast<int>(kRate * 0.5);
    for (int i = 0; i < settle + window; ++i) {
        if (i % 64 == 0)
            dsp.beginBlock(64);
        const double phase = kTwoPi * frequency * i / kRate;
        const StereoSample out = dsp.process(
            {left * std::sin(phase), right * std::sin(phase + rightPhase)});
        if (i < settle)
            continue;
        leftSquares += out.left * out.left;
        rightSquares += out.right * out.right;
    }
    return {std::sqrt(2.0 * leftSquares / window),
            std::sqrt(2.0 * rightSquares / window)};
}

void extraChecks() {
    auto parameters = defaults();
    parameters[kParameterFrequency] = 400.0f;
    parameters[kParameterKnee] = 0.0f;

    // Source. A 25 Hz tone that is out of phase between the channels
    // cancels with Sum. Left and Right keep one channel in both outputs.
    {
        const Levels sum = channels(parameters, 25.0, 0.5, -0.5);
        CHECK(sum.mid < 0.01 && sum.side < 0.01);
        parameters[kParameterSource] = kSourceLeft;
        const Levels left = channels(parameters, 25.0, 0.6, -0.2);
        CHECK_NEAR(left.mid, 0.6, 3e-3);
        CHECK_NEAR(left.side, 0.6, 3e-3);
        parameters[kParameterSource] = kSourceRight;
        const Levels right = channels(parameters, 25.0, 0.6, -0.2);
        CHECK_NEAR(right.mid, 0.2, 3e-3);
        CHECK_NEAR(right.side, 0.2, 3e-3);
        // Source changes nothing far above the crossover frequency.
        const Levels high = channels(parameters, 9000.0, 0.6, -0.2);
        CHECK_NEAR(high.mid, 0.6, 5e-3);
        CHECK_NEAR(high.side, 0.2, 5e-3);
        parameters[kParameterSource] = kSourceSum;
    }

    // Low Gain: +6.02 dB doubles the level far below the crossover
    // frequency and changes nothing far above it.
    {
        parameters[kParameterLowGain] = 6.0206f;
        CHECK_NEAR(measure(parameters, 25.0, 0.25, 0.0).mid, 0.5, 3e-3);
        const Levels high = measure(parameters, 12000.0, 0.25, 0.25);
        CHECK_NEAR(high.mid, 0.25, 3e-3);
        CHECK_NEAR(high.side, 0.25, 3e-3);
        // With Mono below 100 % the low side signal gets the gain too.
        parameters[kParameterMono] = 50.0f;
        CHECK_NEAR(measure(parameters, 25.0, 0.0, 0.25).side, 0.25, 3e-3);
        parameters[kParameterMono] = 100.0f;
        parameters[kParameterLowGain] = 0.0f;
    }

    // High Width scales the side signal far above the crossover frequency.
    {
        parameters[kParameterHighWidth] = 150.0f;
        const Levels wide = measure(parameters, 12000.0, 0.2, 0.2);
        CHECK_NEAR(wide.mid, 0.2, 3e-3);
        CHECK_NEAR(wide.side, 0.3, 4e-3);
        parameters[kParameterHighWidth] = 0.0f;
        CHECK(measure(parameters, 12000.0, 0.2, 0.2).side < 3e-3);
        // Mono 0 % and High Width 100 % leave the low side signal alone.
        parameters[kParameterMono] = 0.0f;
        CHECK_NEAR(measure(parameters, 25.0, 0.2, 0.2).side, 0.2, 3e-3);
        parameters[kParameterMono] = 100.0f;
        parameters[kParameterHighWidth] = 100.0f;
    }

    // Bypass keeps the level of every part and the phase of the filter: the
    // bypassed output is the output with Mono at 0 %.
    {
        auto bypassed = parameters;
        bypassed[kParameterBypass] = 1.0f;
        bypassed[kParameterGain] = 12.0f;
        bypassed[kParameterLowGain] = 6.0f;
        bypassed[kParameterHighWidth] = 0.0f;
        bypassed[kParameterMonitor] = kMonitorRemoved;
        auto neutral = parameters;
        neutral[kParameterMono] = 0.0f;
        const auto a = render(bypassed);
        const auto b = render(neutral);
        double worst = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i)
            worst = std::max(worst, std::abs(a[i].left - b[i].left) +
                                        std::abs(a[i].right - b[i].right));
        CHECK(worst < 1e-12);
    }

    // Linear phase.
    {
        auto linear = parameters;
        linear[kParameterPhase] = kPhaseLinear;
        MonolizerDSP dsp;
        dsp.setSampleRate(kRate);
        dsp.reset(defaults());
        CHECK(dsp.latency() == 0);
        dsp.reset(linear);
        const std::uint32_t latency = dsp.latency();
        CHECK(latency == 8192 / 2 + 8192 / 16);

        // The same levels as the minimum-phase mode.
        const Levels low = measure(linear, 25.0, 0.5, 0.5);
        CHECK_NEAR(low.mid, 0.5, 2e-3);
        CHECK(low.side < 0.01);
        const Levels centre = measure(linear, 400.0, 0.5, 0.5);
        CHECK_NEAR(centre.mid, 0.5, 2e-3);
        CHECK_NEAR(centre.side, 0.25, 5e-3);
        const Levels high = measure(linear, 12000.0, 0.5, 0.5);
        CHECK_NEAR(high.mid, 0.5, 2e-3);
        CHECK_NEAR(high.side, 0.5, 2e-3);

        // The mid signal is the delayed input: no phase shift.
        dsp.reset(linear);
        std::vector<double> input;
        double worstMid = 0.0;
        for (int i = 0; i < 20000; ++i) {
            if (i % 64 == 0)
                dsp.beginBlock(64);
            const double value = 0.3 * std::sin(kTwoPi * 180.0 * i / kRate) +
                                 0.2 * std::sin(kTwoPi * 2300.0 * i / kRate);
            input.push_back(value);
            const StereoSample out = dsp.process({value, 0.4 * value});
            if (i >= static_cast<int>(latency))
                worstMid = std::max(
                    worstMid, std::abs(0.5 * (out.left + out.right) -
                                       0.7 * input[i - latency]));
        }
        CHECK(worstMid < 1e-12);

        // With Mono at 0 % the output is the delayed input, bit for bit.
        linear[kParameterMono] = 0.0f;
        dsp.reset(linear);
        std::vector<StereoSample> sent;
        bool identical = true;
        for (int i = 0; i < 20000; ++i) {
            if (i % 64 == 0)
                dsp.beginBlock(64);
            const StereoSample in{
                static_cast<float>(0.3 * std::sin(0.013 * i) +
                                   0.1 * std::sin(0.41 * i)),
                static_cast<float>(0.25 * std::cos(0.021 * i))};
            sent.push_back(in);
            const StereoSample out = dsp.process(in);
            if (i >= static_cast<int>(latency)) {
                const StereoSample& was = sent[i - latency];
                identical = identical && out.left == was.left &&
                            out.right == was.right;
            }
        }
        CHECK(identical);

        // A change of the crossover frequency reaches the kernel.
        linear[kParameterMono] = 100.0f;
        dsp.reset(linear);
        auto moved = linear;
        moved[kParameterFrequency] = 60.0f;
        dsp.setParameters(moved);
        double sideSquares = 0.0;
        int counted = 0;
        for (int i = 0; i < 96000; ++i) {
            if (i % 64 == 0)
                dsp.beginBlock(64);
            const double s = 0.5 * std::sin(kTwoPi * 200.0 * i / kRate);
            const StereoSample out = dsp.process({s, -s});
            if (i > 72000) {
                const double side = 0.5 * (out.left - out.right);
                sideSquares += side * side;
                ++counted;
            }
        }
        // At 400 Hz the share of 200 Hz in the high part is below 1 %. At
        // 60 Hz it is the value of the response function, 71 %.
        CHECK_NEAR(std::sqrt(2.0 * sideSquares / counted),
                   0.5 * monolizer::dsp::highShare(
                             200.0, monolizer::dsp::tune(60.0, 0.0, kRate),
                             kRate),
                   0.01);

        // A change of Phase at run time gives a finite output.
        dsp.setParameters(parameters);
        CHECK(dsp.latency() == 0);
        dsp.beginBlock(64);
        CHECK(std::isfinite(dsp.process({0.5, 0.1}).left));
    }

    // Auto Frequency puts the crossover above the lowest strong tone.
    {
        auto automatic = parameters;
        automatic[kParameterAutoFrequency] = 1.0f;
        automatic[kParameterFrequency] = 1000.0f;
        MonolizerDSP dsp;
        dsp.setSampleRate(kRate);
        dsp.reset(automatic);
        for (int i = 0; i < 4 * 48000; ++i) {
            if (i % 128 == 0)
                dsp.beginBlock(128);
            // A bass tone at 60 Hz, a weak rumble at 25 Hz, and a louder
            // tone at 3 kHz that is above the search range.
            dsp.process({0.4 * std::sin(kTwoPi * 60.0 * i / kRate) +
                             0.004 * std::sin(kTwoPi * 25.0 * i / kRate) +
                             0.6 * std::sin(kTwoPi * 3000.0 * i / kRate),
                         0.4 * std::sin(kTwoPi * 60.0 * i / kRate)});
        }
        CHECK(dsp.frequency() > 60.0 * 1.4 && dsp.frequency() < 60.0 * 2.9);
        const double found = dsp.frequency();
        // Silence holds the value.
        for (int i = 0; i < 2 * 48000; ++i) {
            if (i % 128 == 0)
                dsp.beginBlock(128);
            dsp.process({0.0, 0.0});
        }
        CHECK_NEAR(dsp.frequency(), found, 1.0);
        // Without Auto Frequency the parameter decides.
        automatic[kParameterAutoFrequency] = 0.0f;
        dsp.setParameters(automatic);
        for (int block = 0; block < 400; ++block) {
            dsp.beginBlock(64);
            for (int i = 0; i < 64; ++i)
                dsp.process({0.0, 0.0});
        }
        CHECK_NEAR(dsp.frequency(), 1000.0, 1e-6);
    }

    // The measurements: width per band and the low-end correlation.
    {
        MonolizerDSP dsp;
        dsp.setSampleRate(kRate);
        dsp.reset(parameters);
        dsp.setAnalysis(true);
        for (int i = 0; i < 2 * 48000; ++i) {
            if (i % 128 == 0)
                dsp.beginBlock(128);
            // 50 Hz with left and right 90 degrees apart, and 2 kHz in the
            // left channel only.
            dsp.process({0.3 * std::sin(kTwoPi * 50.0 * i / kRate) +
                             0.2 * std::sin(kTwoPi * 2000.0 * i / kRate),
                         0.3 * std::cos(kTwoPi * 50.0 * i / kRate)});
        }
        dsp.beginBlock(128);
        const monolizer::dsp::Measurements& m = dsp.measurements();
        // 50 Hz is in band 2 (40 to 57 Hz), 2 kHz in band 13.
        CHECK_NEAR(m.widthIn[2], 1.0, 0.05);
        CHECK(m.widthOut[2] < 0.05);
        CHECK_NEAR(m.widthIn[13], 1.0, 0.05);
        CHECK_NEAR(m.widthOut[13], 1.0, 0.05);
        CHECK(m.level[2] > 0.1 && m.level[13] > 0.05);
        CHECK(m.level[8] < 0.01);
        CHECK(std::abs(m.correlationIn) < 0.1);
        CHECK(m.correlationOut > 0.99);
        CHECK(m.peak >= m.level[2]);
    }
}

} // namespace

int main() {
    auto parameters = defaults();

    for (const float knee : {0.0f, 0.5f, 1.0f}) {
        parameters[kParameterKnee] = knee;
        parameters[kParameterMono] = 100.0f;
        parameters[kParameterFrequency] = 400.0f;

        // Far below the crossover frequency the side signal is gone and the
        // mid signal keeps its level.
        const Levels low = measure(parameters, 25.0, 0.5, 0.5);
        CHECK_NEAR(low.mid, 0.5, 2e-3);
        CHECK(low.side < 0.01);

        // At the crossover frequency the side signal has half its level.
        const Levels centre = measure(parameters, 400.0, 0.5, 0.5);
        CHECK_NEAR(centre.mid, 0.5, 2e-3);
        CHECK_NEAR(centre.side, 0.25, 2e-3);

        // Far above it, both keep their level.
        const Levels high = measure(parameters, 12000.0, 0.5, 0.5);
        CHECK_NEAR(high.mid, 0.5, 2e-3);
        CHECK_NEAR(high.side, 0.5, 6e-3);

        // Mono 0 % changes no level at any frequency.
        parameters[kParameterMono] = 0.0f;
        for (const double frequency : {25.0, 120.0, 400.0, 4000.0}) {
            const Levels flat = measure(parameters, frequency, 0.3, 0.6);
            CHECK_NEAR(flat.mid, 0.3, 2e-3);
            CHECK_NEAR(flat.side, 0.6, 2e-3);
        }

        // Mono 50 % halves the side signal far below the crossover. With a
        // soft knee, 20 Hz is not yet far below 400 Hz.
        parameters[kParameterMono] = 50.0f;
        const Levels half = measure(parameters, 20.0, 0.0, 0.8);
        CHECK_NEAR(half.side,
                   0.8 * monolizer::dsp::relativeWidth(
                             20.0, monolizer::dsp::tune(400.0, knee, kRate),
                             {0.5, 1.0, 1.0}, kRate),
                   2e-3);
        if (knee == 0.0f)
            CHECK_NEAR(half.side, 0.4, 5e-3);
        CHECK(half.mid < 1e-9);
    }

    // The crossover frequency moves the transition.
    parameters = defaults();
    parameters[kParameterKnee] = 0.0f;
    parameters[kParameterFrequency] = 40.0f;
    CHECK(measure(parameters, 400.0, 0.0, 1.0).side > 0.98);
    parameters[kParameterFrequency] = 1000.0f;
    CHECK(measure(parameters, 200.0, 0.0, 1.0).side < 0.05);

    // Output Gain: +6.02 dB doubles the level.
    parameters = defaults();
    parameters[kParameterGain] = 6.0206f;
    CHECK_NEAR(measure(parameters, 4000.0, 0.25, 0.0).mid, 0.5, 2e-3);

    // Monitor. Output with Mono 100 % plus Removed is Output with Mono 0 %.
    parameters = defaults();
    const auto processed = render(parameters);
    parameters[kParameterMonitor] = kMonitorRemoved;
    const auto removed = render(parameters);
    parameters[kParameterMonitor] = kMonitorOutput;
    parameters[kParameterMono] = 0.0f;
    const auto untouched = render(parameters);
    double worstSum = 0.0;
    double removedPeak = 0.0;
    for (std::size_t i = 0; i < processed.size(); ++i) {
        worstSum = std::max(worstSum, std::abs(processed[i].left +
                                               removed[i].left -
                                               untouched[i].left));
        worstSum = std::max(worstSum, std::abs(processed[i].right +
                                               removed[i].right -
                                               untouched[i].right));
        removedPeak = std::max(removedPeak, std::abs(removed[i].left));
        // Removed is a pure side signal.
        CHECK_NEAR(removed[i].left, -removed[i].right, 1e-12);
    }
    CHECK(worstSum < 1e-9);
    CHECK(removedPeak > 0.05);

    // A non-finite input gives a finite output, and the processor recovers.
    MonolizerDSP dsp;
    dsp.setSampleRate(kRate);
    dsp.reset(defaults());
    dsp.beginBlock(16);
    const StereoSample bad = dsp.process({std::nan(""), 1.0});
    CHECK(safeOutputSample(bad.left) == 0.0f || std::isfinite(bad.left));
    CHECK(std::isfinite(safeOutputSample(bad.left)));
    double last = 0.0;
    for (int i = 0; i < 4800; ++i)
        last = dsp.process({0.5, 0.5}).left;
    CHECK_NEAR(last, 0.5, 1e-3);
    CHECK(safeOutputSample(std::nan("")) == 0.0f);
    CHECK(safeOutputSample(100.0) == 8.0f);

    // A change of the crossover frequency and the knee reaches the target.
    dsp.reset(defaults());
    auto moved = defaults();
    moved[kParameterFrequency] = 1000.0f;
    moved[kParameterKnee] = 0.0f;
    dsp.setParameters(moved);
    for (int block = 0; block < 400; ++block) {
        dsp.beginBlock(64);
        for (int i = 0; i < 64; ++i)
            dsp.process({0.0, 0.0});
    }
    Levels peak{0.0, 0.0};
    for (int i = 0; i < 48000; ++i) {
        if (i % 64 == 0)
            dsp.beginBlock(64);
        const double s = std::sin(kTwoPi * 200.0 * i / kRate);
        const StereoSample out = dsp.process({s, -s});
        if (i > 24000)
            peak.side = std::max(peak.side, std::abs(0.5 * (out.left - out.right)));
    }
    CHECK(peak.side < 0.06);

    extraChecks();

    return test::result("dsp");
}
