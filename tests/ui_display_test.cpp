// The visualizer shows what the processor does.

#include <array>
#include <cmath>

#include "MonolizerDSP.hpp"
#include "MonolizerUIDisplay.hpp"
#include "check.h"

using namespace monolizer::plugin;
namespace display = monolizer::ui::display;

namespace {

constexpr double kRate = 48000.0;

// The side gain of the processor for a sine, relative to its mid gain.
double measuredWidth(const MonolizerDSP::Parameters& parameters,
                     const double frequency) {
    MonolizerDSP dsp;
    dsp.setSampleRate(kRate);
    dsp.reset(parameters);
    double mid = 0.0;
    double side = 0.0;
    for (int i = 0; i < 72000; ++i) {
        if (i % 64 == 0)
            dsp.beginBlock(64);
        const double s = std::sin(6.283185307179586 * frequency * i / kRate);
        // Mid amplitude 0.5 and side amplitude 0.5.
        const StereoSample out = dsp.process({s, 0.0});
        if (i < 48000)
            continue;
        mid = std::max(mid, std::abs(0.5 * (out.left + out.right)));
        side = std::max(side, std::abs(0.5 * (out.left - out.right)));
    }
    return side / mid;
}

} // namespace

int main() {
    // The frequency scale.
    CHECK_NEAR(display::frequencyAt(0.0), 20.0, 1e-9);
    CHECK_NEAR(display::frequencyAt(1.0), 5000.0, 1e-6);
    CHECK_NEAR(display::positionOf(display::frequencyAt(0.37)), 0.37, 1e-9);
    CHECK_NEAR(display::positionOf(1.0), 0.0, 1e-9);

    MonolizerDSP::Parameters parameters{};
    for (std::uint32_t i = 0; i < kParameterCount; ++i)
        parameters[i] = kParameterSpecs[i].defaultValue;

    for (const float knee : {0.0f, 0.5f, 1.0f}) {
        for (const float mono : {100.0f, 60.0f, 0.0f}) {
            for (const float cutoff : {60.0f, 120.0f, 400.0f}) {
                parameters[kParameterKnee] = knee;
                parameters[kParameterMono] = mono;
                parameters[kParameterFrequency] = cutoff;
                for (const double frequency :
                     {30.0, 80.0, 120.0, 250.0, 600.0, 3000.0}) {
                    const double plotted = display::stereoWidth(
                        frequency, {cutoff, knee, mono, 0.0, 100.0}, kRate);
                    CHECK(plotted >= 0.0 && plotted <= 1.0 + 1e-9);
                    CHECK_NEAR(plotted, measuredWidth(parameters, frequency),
                               4e-3);
                }
            }
        }
    }

    // Low Gain and High Width: the plotted width is the measured width.
    parameters[kParameterKnee] = 0.3f;
    parameters[kParameterMono] = 70.0f;
    parameters[kParameterFrequency] = 200.0f;
    parameters[kParameterLowGain] = 6.0f;
    parameters[kParameterHighWidth] = 160.0f;
    for (const double frequency : {30.0, 120.0, 200.0, 450.0, 3000.0})
        CHECK_NEAR(display::stereoWidth(frequency,
                                        {200.0, 0.3, 70.0, 6.0, 160.0}, kRate),
                   measuredWidth(parameters, frequency), 6e-3);

    // Mono sets the width far below the crossover frequency, and the width
    // far above it is High Width.
    CHECK_NEAR(display::stereoWidth(1.0, {1000.0, 0.0, 100.0, 0.0, 100.0}, kRate),
               0.0, 1e-3);
    CHECK_NEAR(display::stereoWidth(1.0, {1000.0, 0.0, 25.0, 0.0, 100.0}, kRate),
               0.75, 1e-3);
    CHECK_NEAR(display::stereoWidth(20000.0, {120.0, 0.5, 100.0, 0.0, 100.0}, kRate),
               1.0, 1e-3);
    CHECK_NEAR(display::stereoWidth(20000.0, {120.0, 0.5, 100.0, 0.0, 200.0}, kRate),
               2.0, 2e-3);

    // The body of the visualizer: a thin tube where the output is mono, the
    // full radius where the stereo image is unchanged.
    CHECK_NEAR(display::bodyRadius(0.0, {1000.0, 0.0, 100.0, 0.0, 100.0}, kRate),
               display::kTubeRadius, 1e-3);
    CHECK_NEAR(display::bodyRadius(1.0, {60.0, 0.0, 100.0, 0.0, 100.0}, kRate),
               1.0, 1e-3);
    CHECK_NEAR(display::bodyRadius(0.0, {500.0, 0.5, 0.0, 0.0, 100.0}, kRate),
               1.0, 1e-9);
    // A width above 100 % gives a larger radius that still fits.
    CHECK_NEAR(display::radiusForWidth(1.0), 1.0, 1e-12);
    CHECK(display::radiusForWidth(2.0) > 1.1 &&
          display::radiusForWidth(2.0) < 1.2);
    CHECK_NEAR(display::radiusForWidth(5.0), display::radiusForWidth(2.0), 1e-12);
    for (const double knee : {0.0, 0.5, 1.0}) {
        double previous = 0.0;
        const display::Settings settings{300.0, knee, 80.0, 0.0, 100.0};
        for (int i = 0; i <= 50; ++i) {
            const double radius = display::bodyRadius(i / 50.0, settings, kRate);
            CHECK(radius >= display::kTubeRadius - 1e-9 && radius <= 1.0 + 1e-9);
            // The body never narrows toward the high frequencies.
            CHECK(radius >= previous - 1e-9);
            previous = radius;
            // Both ways to ask for the radius agree.
            CHECK_NEAR(radius,
                       display::bodyRadius(
                           i / 50.0, monolizer::dsp::tune(300.0, knee, kRate),
                           display::widthSettings(settings), kRate),
                       1e-12);
        }
    }

    // The measured bands: a value at a band centre is the value of that
    // band, and a value between two centres is between the two.
    {
        std::array<float, monolizer::dsp::kBandCount> values{};
        for (std::size_t band = 0; band < values.size(); ++band)
            values[band] = static_cast<float>(band);
        for (std::size_t band = 0; band < values.size(); ++band)
            CHECK_NEAR(display::bandValueAt(
                           display::positionOf(monolizer::dsp::bandCentre(band)),
                           values),
                       static_cast<double>(band), 1e-6);
        CHECK_NEAR(display::bandValueAt(0.0, values), 0.0, 1e-9);
        CHECK_NEAR(display::bandValueAt(1.0, values), 15.0, 1e-9);
        // The last band ends at the end of the axis.
        CHECK_NEAR(monolizer::dsp::kLowestBandEdge *
                       std::pow(2.0, monolizer::dsp::kBandCount / 2.0),
                   5120.0, 1e-6);
    }
    CHECK(display::brightness(0.0) == 0.0);
    CHECK(display::brightness(0.001) == 0.0);
    CHECK_NEAR(display::brightness(0.0158), 0.5, 0.01);
    CHECK(display::brightness(1.0) == 1.0);

    // A drag over the whole axis is the whole frequency scale.
    CHECK(display::axisLength() > 1.5 && display::axisLength() < 2.2);
    CHECK_NEAR(display::dragFrequency(20.0, display::axisLength()), 5000.0, 1e-6);
    CHECK_NEAR(display::dragFrequency(200.0, 0.0), 200.0, 1e-12);
    CHECK(display::dragFrequency(200.0, -0.3) < 200.0);

    // The projection: the axis runs from left to right, the high end is
    // nearer to the viewer, and the whole body fits a window with an aspect
    // of 2 that shows 2.5 units in width.
    CHECK(display::project(0.0, 0.0, 0.0).x < display::project(1.0, 0.0, 0.0).x);
    CHECK(display::project(1.0, 0.0, 0.0).depth >
          display::project(0.0, 0.0, 0.0).depth);
    for (int i = 0; i <= 20; ++i) {
        for (int j = 0; j < 24; ++j) {
            const display::Projected p =
                display::project(i / 20.0, 1.0, 6.283185307 * j / 24.0);
            CHECK(std::abs(p.x) < 1.25);
            CHECK(std::abs(p.y) < 0.6);
            // The largest radius, for a width of 200 %.
            const display::Projected wide = display::project(
                i / 20.0, display::radiusForWidth(2.0),
                6.283185307 * j / 24.0);
            CHECK(std::abs(wide.y) < 0.625);
        }
    }

    return test::result("ui-display");
}
