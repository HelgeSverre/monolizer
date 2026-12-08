// The split filter: the response functions, the knee, and the phase relation
// of the parts.

#include <cmath>

#include "check.h"
#include "width_filter.h"

using namespace monolizer::dsp;

namespace {

struct Measured {
    double full; // amplitude of the allpassed signal
    double high; // amplitude of the high part
    double low;  // amplitude of the low part
    double sum;  // amplitude of full + high
};

// Steady-state amplitudes for a sine with an amplitude of 1. RMS times
// sqrt(2), so the reading does not depend on the sample phase.
Measured measure(const double frequency, const Tuning& tuning,
                 const double sampleRate) {
    SplitFilter filter;
    const int settle = static_cast<int>(sampleRate);
    const int window = static_cast<int>(sampleRate * 0.5);
    double sums[4]{};
    for (int i = 0; i < settle + window; ++i) {
        const double input =
            std::sin(2.0 * kPi * frequency * static_cast<double>(i) / sampleRate);
        const SplitOutput out = filter.process(input, tuning);
        if (i < settle)
            continue;
        const double values[4] = {out.full, out.high, out.full - out.high,
                                  out.full + out.high};
        for (int k = 0; k < 4; ++k)
            sums[k] += values[k] * values[k];
    }
    const auto level = [window](const double sum) {
        return std::sqrt(2.0 * sum / window);
    };
    return {level(sums[0]), level(sums[1]), level(sums[2]), level(sums[3])};
}

WidthSettings mono(const double amount) { return {amount, 1.0, 1.0}; }

} // namespace

int main() {
    const double rates[] = {44100.0, 48000.0, 96000.0};
    const double knees[] = {0.0, 0.3, 0.5, 1.0};
    const double cutoffs[] = {20.0, 120.0, 1000.0};

    // The corner frequencies: equal at Knee 0, four octaves apart at Knee 1,
    // and symmetric about their centre on a logarithmic scale.
    const auto hard = stageRatios(0.0);
    CHECK_NEAR(hard[0], hard[kStageCount - 1], 1e-12);
    const auto soft = stageRatios(1.0);
    CHECK_NEAR(std::log2(soft[kStageCount - 1] / soft[0]),
               kMaximumSpreadOctaves, 1e-9);
    CHECK_NEAR(soft[0] * soft[3], soft[1] * soft[2], 1e-9);

    for (const double rate : rates) {
        for (const double knee : knees) {
            for (const double cutoff : cutoffs) {
                const Tuning tuning = tune(cutoff, knee, rate);
                // The share is 50 % at the crossover frequency.
                CHECK_NEAR(highShare(cutoff, tuning, rate), 0.5, 1e-6);
                CHECK_NEAR(relativeWidth(cutoff, tuning, mono(1.0), rate), 0.5,
                           1e-6);
                // It rises with the frequency, from 0 to 1.
                double previous = 0.0;
                for (double f = 1.0; f < rate * 0.45; f *= 1.3) {
                    const double share = highShare(f, tuning, rate);
                    CHECK(share >= previous && share <= 1.0);
                    previous = share;
                }
                CHECK(previous > 0.99);
                // Mono 70 % leaves 30 % of the width at the bottom.
                CHECK_NEAR(relativeWidth(0.01, tune(1000.0, 0.0, rate),
                                         mono(0.7), rate),
                           0.3, 1e-3);
                // Mono 0 % changes no width.
                CHECK_NEAR(relativeWidth(cutoff * 0.7, tuning, mono(0.0), rate),
                           1.0, 1e-12);
            }
        }
    }

    // Low Gain and High Width in the width function.
    {
        const Tuning tuning = tune(200.0, 0.0, 48000.0);
        // Far above the crossover frequency the width is High Width.
        CHECK_NEAR(relativeWidth(15000.0, tuning, {1.0, 1.0, 1.5}, 48000.0),
                   1.5, 1e-3);
        CHECK_NEAR(relativeWidth(15000.0, tuning, {1.0, 2.0, 0.0}, 48000.0),
                   0.0, 1e-3);
        // Low Gain scales the low mid and the low side by the same factor,
        // so the width far below the crossover frequency stays 1 - Mono.
        CHECK_NEAR(relativeWidth(1.0, tuning, {0.25, 3.0, 1.0}, 48000.0), 0.75,
                   1e-3);
        // A louder low part moves the 50 % point up.
        CHECK(relativeWidth(200.0, tuning, {1.0, 2.0, 1.0}, 48000.0) < 0.5);
    }

    // Knee: a soft knee starts to open earlier and is complete later.
    {
        const Tuning hardTuning = tune(200.0, 0.0, 48000.0);
        const Tuning softTuning = tune(200.0, 1.0, 48000.0);
        CHECK(highShare(60.0, softTuning, 48000.0) >
              2.0 * highShare(60.0, hardTuning, 48000.0));
        CHECK(highShare(800.0, softTuning, 48000.0) <
              highShare(800.0, hardTuning, 48000.0));
        // At Knee 0 the share falls by 48 dB per octave far below the
        // crossover frequency.
        const double a = highShare(10.0, hardTuning, 48000.0);
        const double b = highShare(5.0, hardTuning, 48000.0);
        CHECK_NEAR(20.0 * std::log10(a / b), 48.0, 0.5);
    }

    // The filter does what the response function says. The allpassed signal
    // keeps its level. The high part is in phase with it: the amplitude of
    // their sum is the sum of their amplitudes, and the amplitude of the
    // low part is the difference.
    for (const double knee : knees) {
        const Tuning tuning = tune(150.0, knee, 48000.0);
        for (const double frequency : {40.0, 150.0, 420.0, 3000.0}) {
            const double share = highShare(frequency, tuning, 48000.0);
            const Measured m = measure(frequency, tuning, 48000.0);
            CHECK_NEAR(m.full, 1.0, 1e-3);
            CHECK_NEAR(m.high, share, 1e-3);
            CHECK_NEAR(m.low, 1.0 - share, 1e-3);
            CHECK_NEAR(m.sum, 1.0 + share, 2e-3);
        }
    }

    // A non-finite input gives silence and leaves a usable filter.
    SplitFilter filter;
    const Tuning tuning = tune(120.0, 0.5, 48000.0);
    const SplitOutput bad = filter.process(std::nan(""), tuning);
    CHECK(bad.full == 0.0 && bad.high == 0.0);
    const SplitOutput next = filter.process(1.0, tuning);
    CHECK(std::isfinite(next.full) && std::isfinite(next.high));

    return test::result("width-filter");
}
