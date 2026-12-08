// Parameter specs: ranges, clamping, and the control position scale.

#include <cmath>
#include <cstring>

#include "Parameters.hpp"
#include "check.h"

using namespace monolizer::plugin;

int main() {
    // The IDs are a contract with host sessions.
    CHECK(kParameterFrequency == 0);
    CHECK(kParameterKnee == 1);
    CHECK(kParameterMono == 2);
    CHECK(kParameterMonitor == 3);
    CHECK(kParameterGain == 4);
    CHECK(kParameterBypass == 5);
    CHECK(kParameterSource == 6);
    CHECK(kParameterLowGain == 7);
    CHECK(kParameterHighWidth == 8);
    CHECK(kParameterAutoFrequency == 9);
    CHECK(kParameterPhase == 10);
    CHECK(kParameterCount == 11);
    CHECK(std::strcmp(kParameterSpecs[kParameterBypass].symbol, "dpf_bypass") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterSource].symbol, "source") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterLowGain].symbol, "low_gain") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterHighWidth].symbol, "high_width") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterAutoFrequency].symbol, "auto_frequency") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterPhase].symbol, "phase") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterFrequency].symbol, "frequency") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterKnee].symbol, "knee") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterMono].symbol, "mono") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterMonitor].symbol, "monitor") == 0);
    CHECK(std::strcmp(kParameterSpecs[kParameterGain].symbol, "gain") == 0);

    for (std::uint32_t i = 0; i < kParameterCount; ++i) {
        const ParameterSpec& spec = kParameterSpecs[i];
        CHECK(spec.minimum < spec.maximum);
        CHECK(spec.defaultValue >= spec.minimum);
        CHECK(spec.defaultValue <= spec.maximum);
        for (std::uint32_t j = i + 1; j < kParameterCount; ++j)
            CHECK(std::strcmp(spec.symbol, kParameterSpecs[j].symbol) != 0);

        CHECK(clampParameter(i, spec.minimum - 1000.0f) == spec.minimum);
        CHECK(clampParameter(i, spec.maximum + 1000.0f) == spec.maximum);
        CHECK(clampParameter(i, std::nanf("")) == spec.defaultValue);
        CHECK(clampParameter(i, INFINITY) == spec.defaultValue);

        CHECK_NEAR(normaliseParameter(i, spec.minimum), 0.0, 1e-6);
        CHECK_NEAR(normaliseParameter(i, spec.maximum), 1.0, 1e-6);
        for (const float position : {0.0f, 0.25f, 0.5f, 0.8f, 1.0f}) {
            const float value = denormaliseParameter(i, position);
            CHECK(value >= spec.minimum && value <= spec.maximum);
            if (!spec.integer)
                CHECK_NEAR(normaliseParameter(i, value), position, 1e-4);
        }
        CHECK(denormaliseParameter(i, -3.0f) == spec.minimum);
        CHECK(denormaliseParameter(i, 3.0f) == spec.maximum);
    }

    // Monitor holds whole numbers.
    CHECK(clampParameter(kParameterMonitor, 0.4f) == 0.0f);
    CHECK(clampParameter(kParameterMonitor, 0.6f) == 1.0f);
    CHECK(kMonitorNames.size() ==
          static_cast<std::size_t>(kParameterSpecs[kParameterMonitor].maximum) + 1);
    CHECK(kSourceNames.size() ==
          static_cast<std::size_t>(kParameterSpecs[kParameterSource].maximum) + 1);
    CHECK(kPhaseNames.size() ==
          static_cast<std::size_t>(kParameterSpecs[kParameterPhase].maximum) + 1);

    // Programs: the first is the default state, and every value is valid.
    for (std::uint32_t i = 0; i < kParameterCount; ++i)
        CHECK(kPrograms[0].values[i] == kParameterSpecs[i].defaultValue);
    for (const Program& program : kPrograms) {
        CHECK(program.name != nullptr && program.name[0] != 0);
        for (std::uint32_t i = 0; i < kParameterCount; ++i)
            CHECK(clampParameter(i, program.values[i]) == program.values[i]);
        // A program never starts bypassed or on the Removed monitor.
        CHECK(program.values[kParameterBypass] == 0.0f);
        CHECK(program.values[kParameterMonitor] == 0.0f);
    }
    // Knee is continuous.
    CHECK(clampParameter(kParameterKnee, 0.37f) == 0.37f);

    // Frequency is logarithmic: the centre position is the geometric mean.
    CHECK_NEAR(denormaliseParameter(kParameterFrequency, 0.5f), 141.42, 0.01);
    CHECK(clampParameter(99, 1.0f) == 0.0f);

    return test::result("parameter");
}
