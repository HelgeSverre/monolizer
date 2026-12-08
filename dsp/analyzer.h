#pragma once

// Measurements of the signal for the editor and for Auto Frequency.
//
// - Sixteen half-octave bands from 20 Hz to 5 kHz. For each band: the level
//   of the output, and the stereo width of the input and of the output. The
//   width is the level of the side signal divided by the level of the mid
//   signal, limited to 1. 0 is mono and 1 is a signal in one channel only.
// - The correlation of left and right below the crossover frequency, for the
//   input and for the output. +1 is mono, 0 is unrelated, -1 is out of
//   phase.
// - The lowest strong band of the input, for Auto Frequency.
//
// Sums are collected for each sample and smoothed once for each block.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "width_filter.h"

namespace monolizer::dsp {

inline constexpr std::size_t kBandCount = 16;
inline constexpr double kLowestBandEdge = 20.0;

// The centre frequency of a band. Band k covers half an octave.
inline double bandCentre(const std::size_t band) noexcept {
    return kLowestBandEdge *
           std::pow(2.0, (static_cast<double>(band) + 0.5) / 2.0);
}

struct Measurements {
    std::array<float, kBandCount> level{};       // output, RMS
    std::array<float, kBandCount> widthIn{};     // 0 to 1
    std::array<float, kBandCount> widthOut{};    // 0 to 1
    float correlationIn = 1.0f;                  // -1 to 1
    float correlationOut = 1.0f;                 // -1 to 1
    float lowestStrongBand = 0.0f;               // Hz, 0 when there is no signal
    float peak = 0.0f;                           // output, largest band level
};

class Analyzer {
public:
    void setSampleRate(const double sampleRate) noexcept {
        sampleRate_ = sampleRate;
        for (std::size_t band = 0; band < kBandCount; ++band)
            g_[band] = prewarp(bandCentre(band), sampleRate);
        reset();
    }

    void reset() noexcept {
        for (auto& filters : filters_)
            for (Bandpass& filter : filters)
                filter = Bandpass{};
        for (auto& sums : sums_)
            sums.fill(0.0);
        for (auto& energy : energy_)
            energy.fill(0.0);
        lowpass_ = {};
        products_.fill(0.0);
        smoothed_.fill(0.0);
        frames_ = 0;
    }

    // One sample of the input and of the output, both as mid and side.
    // `crossover` is the prewarped crossover frequency.
    void process(const double midIn, const double sideIn, const double midOut,
                 const double sideOut, const double crossover) noexcept {
        const double signals[4] = {midIn, sideIn, midOut, sideOut};
        for (std::size_t s = 0; s < 4; ++s) {
            for (std::size_t band = 0; band < kBandCount; ++band) {
                const double value =
                    filters_[s][band].process(signals[s], g_[band]);
                sums_[s][band] += value * value;
            }
        }
        // Left and right below the crossover frequency.
        const double channels[4] = {midIn + sideIn, midIn - sideIn,
                                    midOut + sideOut, midOut - sideOut};
        double low[4]{};
        for (std::size_t c = 0; c < 4; ++c)
            low[c] = lowpass_[c][1].lowpass(
                lowpass_[c][0].lowpass(channels[c], crossover), crossover);
        products_[0] += low[0] * low[0];
        products_[1] += low[1] * low[1];
        products_[2] += low[0] * low[1];
        products_[3] += low[2] * low[2];
        products_[4] += low[3] * low[3];
        products_[5] += low[2] * low[3];
        ++frames_;
    }

    // Call at the end of a block. Smooths the sums of the block with a time
    // constant of 120 ms.
    void endBlock() noexcept {
        if (frames_ == 0)
            return;
        const double blend =
            1.0 - std::exp(-static_cast<double>(frames_) /
                           (0.120 * sampleRate_));
        const double scale = 1.0 / static_cast<double>(frames_);
        for (std::size_t s = 0; s < 4; ++s) {
            for (std::size_t band = 0; band < kBandCount; ++band) {
                energy_[s][band] +=
                    (sums_[s][band] * scale - energy_[s][band]) * blend;
                sums_[s][band] = 0.0;
            }
        }
        for (std::size_t i = 0; i < products_.size(); ++i) {
            smoothed_[i] += (products_[i] * scale - smoothed_[i]) * blend;
            products_[i] = 0.0;
        }
        frames_ = 0;
    }

    Measurements measurements() const noexcept {
        Measurements result;
        // Below this energy a band counts as silent: -90 dB.
        constexpr double kFloor = 1e-9;
        double strongest = 0.0;
        for (std::size_t band = 0; band < kBandCount; ++band) {
            const double total = energy_[2][band] + energy_[3][band];
            result.level[band] = static_cast<float>(std::sqrt(total));
            result.peak = std::max(result.peak, result.level[band]);
            result.widthIn[band] = width(energy_[0][band], energy_[1][band]);
            result.widthOut[band] = width(energy_[2][band], energy_[3][band]);
            if (band < kAutoBands)
                strongest = std::max(strongest,
                                     energy_[0][band] + energy_[1][band]);
        }
        result.correlationIn =
            correlation(smoothed_[0], smoothed_[1], smoothed_[2]);
        result.correlationOut =
            correlation(smoothed_[3], smoothed_[4], smoothed_[5]);
        // The lowest band of the input within 6 dB of the strongest band
        // below 640 Hz.
        if (strongest > kFloor) {
            for (std::size_t band = 0; band < kAutoBands; ++band) {
                if (energy_[0][band] + energy_[1][band] >= 0.25 * strongest) {
                    result.lowestStrongBand =
                        static_cast<float>(bandCentre(band));
                    break;
                }
            }
        }
        return result;
    }

private:
    // Bands 0 to 9 have centres from 24 Hz to 538 Hz.
    static constexpr std::size_t kAutoBands = 10;
    // A bandwidth of half an octave.
    static constexpr double kDamping = 1.0 / 2.87;

    struct Bandpass {
        double ic1 = 0.0;
        double ic2 = 0.0;

        // A state-variable bandpass with a gain of 1 at its centre.
        double process(const double input, const double g) noexcept {
            const double a1 = 1.0 / (1.0 + g * (g + kDamping));
            const double a2 = g * a1;
            const double v3 = input - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + g * a2 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            if (!std::isfinite(v1)) {
                ic1 = 0.0;
                ic2 = 0.0;
                return 0.0;
            }
            return kDamping * v1;
        }
    };

    static float width(const double mid, const double side) noexcept {
        if (mid + side < 1e-12)
            return 0.0f;
        return static_cast<float>(
            std::min(1.0, std::sqrt(side / std::max(mid, 1e-15))));
    }

    static float correlation(const double left, const double right,
                             const double cross) noexcept {
        const double power = std::sqrt(left * right);
        if (!(power > 1e-12))
            return 1.0f;
        return static_cast<float>(std::clamp(cross / power, -1.0, 1.0));
    }

    double sampleRate_ = 48000.0;
    std::array<double, kBandCount> g_{};
    std::array<std::array<Bandpass, kBandCount>, 4> filters_{};
    std::array<std::array<double, kBandCount>, 4> sums_{};
    std::array<std::array<double, kBandCount>, 4> energy_{};
    std::array<std::array<OnePole, 2>, 4> lowpass_{};
    std::array<double, 6> products_{};
    std::array<double, 6> smoothed_{};
    std::uint32_t frames_ = 0;
};

} // namespace monolizer::dsp
