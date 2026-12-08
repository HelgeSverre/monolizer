// The linear-phase parts: the transform, the kernel, and the convolver.

#include <cmath>
#include <vector>

#include "check.h"
#include "linear_phase.h"

using namespace monolizer::dsp;

namespace {

// The gain of the kernel at a frequency. The kernel is symmetric about its
// centre, so the response is real after the delay is taken out.
double kernelGain(const LowKernel& kernel, const double frequency,
                  const double sampleRate) {
    const double centre = static_cast<double>(kernel.centre());
    double sum = 0.0;
    for (std::size_t i = 0; i < kernel.length(); ++i)
        sum += kernel.taps()[i] *
               std::cos(2.0 * kPi * frequency *
                        (static_cast<double>(i) - centre) / sampleRate);
    return sum;
}

} // namespace

int main() {
    // Forward and inverse give the input back. A sine fills one bin pair.
    {
        Fft fft;
        fft.prepare(64);
        std::vector<Complex> data(64);
        for (std::size_t i = 0; i < 64; ++i)
            data[i] = std::sin(2.0 * kPi * 5.0 * static_cast<double>(i) / 64.0) +
                      0.25;
        const std::vector<Complex> original = data;
        fft.forward(data.data());
        CHECK_NEAR(std::abs(data[0]), 16.0, 1e-9);
        CHECK_NEAR(std::abs(data[5]), 32.0, 1e-9);
        CHECK_NEAR(std::abs(data[59]), 32.0, 1e-9);
        CHECK(std::abs(data[6]) < 1e-9);
        fft.inverse(data.data());
        double worst = 0.0;
        for (std::size_t i = 0; i < 64; ++i)
            worst = std::max(worst, std::abs(data[i] - original[i]));
        CHECK(worst < 1e-12);
    }

    CHECK(kernelLengthFor(44100.0) == 8192);
    CHECK(kernelLengthFor(48000.0) == 8192);
    CHECK(kernelLengthFor(88200.0) == 16384);
    CHECK(kernelLengthFor(96000.0) == 16384);
    CHECK(kernelLengthFor(192000.0) == 32768);

    // The kernel: symmetric, a gain of 1 at 0 Hz, and the low share of the
    // width filter at other frequencies.
    for (const double rate : {48000.0, 96000.0}) {
        LowKernel kernel;
        kernel.prepare(kernelLengthFor(rate));
        for (const double knee : {0.0, 0.5, 1.0}) {
            for (const double cutoff : {60.0, 120.0, 400.0}) {
                const Tuning tuning = tune(cutoff, knee, rate);
                kernel.design(tuning, rate);
                const std::size_t n = kernel.length();
                double sum = 0.0;
                double asymmetry = 0.0;
                for (std::size_t i = 0; i < n; ++i)
                    sum += kernel.taps()[i];
                for (std::size_t i = 1; i < n / 2; ++i)
                    asymmetry = std::max(
                        asymmetry, std::abs(kernel.taps()[n / 2 - i] -
                                            kernel.taps()[n / 2 + i]));
                CHECK_NEAR(sum, 1.0, 1e-12);
                CHECK(asymmetry < 1e-12);
                for (const double factor : {0.25, 0.5, 1.0, 2.0, 4.0, 16.0}) {
                    const double frequency = cutoff * factor;
                    CHECK_NEAR(kernelGain(kernel, frequency, rate),
                               1.0 - highShare(frequency, tuning, rate), 0.02);
                }
            }
        }
    }

    // The convolver gives the direct convolution, delayed by latency().
    {
        constexpr std::size_t kLength = 256;
        std::vector<double> taps(kLength);
        for (std::size_t i = 0; i < kLength; ++i)
            taps[i] = std::sin(0.37 * static_cast<double>(i)) /
                      (1.0 + 0.05 * static_cast<double>(i));
        PartitionedConvolver convolver;
        convolver.prepare(kLength);
        convolver.setKernel(taps.data());
        CHECK(convolver.latency() == kLength / 16);

        constexpr std::size_t kFrames = 2000;
        std::vector<double> first(kFrames);
        std::vector<double> second(kFrames);
        for (std::size_t i = 0; i < kFrames; ++i) {
            first[i] = std::sin(0.011 * static_cast<double>(i * i % 977));
            second[i] = i == 40 ? 1.0 : 0.0;
        }
        double worst = 0.0;
        for (std::size_t i = 0; i < kFrames; ++i) {
            const double input[2] = {first[i], second[i]};
            double output[2];
            convolver.process(input, output);
            if (i < convolver.latency())
                continue;
            const std::size_t at = i - convolver.latency();
            double expected = 0.0;
            for (std::size_t k = 0; k < kLength && k <= at; ++k)
                expected += taps[k] * first[at - k];
            worst = std::max(worst, std::abs(output[0] - expected));
            // The second channel has an impulse: its output is the kernel.
            const double tap =
                at >= 40 && at - 40 < kLength ? taps[at - 40] : 0.0;
            worst = std::max(worst, std::abs(output[1] - tap));
        }
        CHECK(worst < 1e-10);

        // reset() clears the history.
        convolver.reset();
        const double silence[2] = {0.0, 0.0};
        double output[2];
        double residue = 0.0;
        for (std::size_t i = 0; i < 600; ++i) {
            convolver.process(silence, output);
            residue = std::max(residue, std::abs(output[0]) + std::abs(output[1]));
        }
        CHECK(residue == 0.0);
    }

    // The delay.
    {
        Delay delay;
        delay.prepare(7);
        for (int i = 0; i < 20; ++i) {
            const double out = delay.process(static_cast<double>(i + 1));
            CHECK(out == (i < 7 ? 0.0 : static_cast<double>(i - 6)));
        }
    }

    return test::result("linear-phase");
}
