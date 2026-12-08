#pragma once

// Linear-phase version of the split: a symmetric FIR filter that gives the
// low part of a signal with no phase shift, only a delay.
//
// - Fft: a radix-2 transform.
// - LowKernel: designs the FIR kernel. Its magnitude is the low share of the
//   width filter, 1 - highShare(f), so both modes have the same response.
// - PartitionedConvolver: applies the kernel to two signals. The kernel is
//   cut into 16 parts. Each part is applied in the frequency domain, one
//   block at a time. This costs far less than a direct FIR filter.
//
// The objects allocate in prepare(). The other functions do not allocate.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

#include "width_filter.h"

namespace monolizer::dsp {

using Complex = std::complex<double>;

class Fft {
public:
    // `size` is a power of two.
    void prepare(const std::size_t size) {
        size_ = size;
        twiddles_.resize(size / 2);
        for (std::size_t k = 0; k < size / 2; ++k)
            twiddles_[k] = std::polar(
                1.0, -2.0 * kPi * static_cast<double>(k) /
                         static_cast<double>(size));
        reversed_.resize(size);
        std::size_t bits = 0;
        while ((std::size_t{1} << bits) < size)
            ++bits;
        for (std::size_t i = 0; i < size; ++i) {
            std::size_t r = 0;
            for (std::size_t b = 0; b < bits; ++b)
                if (i & (std::size_t{1} << b))
                    r |= std::size_t{1} << (bits - 1 - b);
            reversed_[i] = r;
        }
    }

    std::size_t size() const noexcept { return size_; }

    void forward(Complex* const data) const noexcept { run(data, false); }

    // The inverse includes the factor 1 / size.
    void inverse(Complex* const data) const noexcept {
        run(data, true);
        const double scale = 1.0 / static_cast<double>(size_);
        for (std::size_t i = 0; i < size_; ++i)
            data[i] *= scale;
    }

private:
    void run(Complex* const data, const bool inverse) const noexcept {
        for (std::size_t i = 0; i < size_; ++i)
            if (reversed_[i] > i)
                std::swap(data[i], data[reversed_[i]]);
        for (std::size_t length = 2; length <= size_; length *= 2) {
            const std::size_t half = length / 2;
            const std::size_t step = size_ / length;
            for (std::size_t start = 0; start < size_; start += length) {
                for (std::size_t k = 0; k < half; ++k) {
                    const Complex w = inverse ? std::conj(twiddles_[k * step])
                                              : twiddles_[k * step];
                    const Complex odd = data[start + k + half] * w;
                    const Complex even = data[start + k];
                    data[start + k] = even + odd;
                    data[start + k + half] = even - odd;
                }
            }
        }
    }

    std::size_t size_ = 0;
    std::vector<Complex> twiddles_;
    std::vector<std::size_t> reversed_;
};

// The kernel length for a sample rate: 8192 taps up to 48 kHz, and twice as
// many for each doubling of the rate, so the frequency resolution stays the
// same.
inline std::size_t kernelLengthFor(const double sampleRate) noexcept {
    std::size_t length = 8192;
    double rate = 48000.0;
    while (sampleRate > rate * 1.01 && length < 65536) {
        length *= 2;
        rate *= 2.0;
    }
    return length;
}

class LowKernel {
public:
    void prepare(const std::size_t length) {
        fft_.prepare(length);
        spectrum_.assign(length, Complex{});
        taps_.assign(length, 0.0);
    }

    std::size_t length() const noexcept { return taps_.size(); }
    // The delay of the kernel in samples.
    std::size_t centre() const noexcept { return taps_.size() / 2; }
    const double* taps() const noexcept { return taps_.data(); }

    // Design the kernel for the corner frequencies in `tuning`.
    void design(const Tuning& tuning, const double sampleRate) noexcept {
        const std::size_t n = taps_.size();
        for (std::size_t k = 0; k <= n / 2; ++k) {
            const double frequency =
                sampleRate * static_cast<double>(k) / static_cast<double>(n);
            const double low = k == 0 ? 1.0
                                      : 1.0 - highShare(frequency, tuning,
                                                        sampleRate);
            // The factor (-1)^k moves the centre of the kernel to n / 2.
            const double value = (k % 2 == 0) ? low : -low;
            spectrum_[k] = value;
            if (k != 0 && k != n / 2)
                spectrum_[n - k] = value;
        }
        fft_.inverse(spectrum_.data());
        // A Hann window ends the kernel without a step. Then the sum is set
        // to 1, so the gain of the low part at 0 Hz is exact.
        double sum = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double window =
                0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) /
                                     static_cast<double>(n));
            taps_[i] = spectrum_[i].real() * window;
            sum += taps_[i];
        }
        if (std::abs(sum) > 1e-12)
            for (double& tap : taps_)
                tap /= sum;
    }

private:
    Fft fft_;
    std::vector<Complex> spectrum_;
    std::vector<double> taps_;
};

class PartitionedConvolver {
public:
    static constexpr std::size_t kParts = 16;
    static constexpr std::size_t kChannels = 2;

    // `kernelLength` is a power of two, 16 or more.
    void prepare(const std::size_t kernelLength) {
        part_ = kernelLength / kParts;
        fft_.prepare(2 * part_);
        kernel_.assign(kParts * 2 * part_, Complex{});
        sum_.assign(2 * part_, Complex{});
        for (Channel& channel : channels_) {
            channel.input.assign(2 * part_, 0.0);
            channel.output.assign(part_, 0.0);
            channel.history.assign(kParts * 2 * part_, Complex{});
        }
        reset();
    }

    // The delay that the block processing adds, in samples. The delay of
    // the kernel itself comes on top of it.
    std::size_t latency() const noexcept { return part_; }

    void reset() noexcept {
        for (Channel& channel : channels_) {
            std::fill(channel.input.begin(), channel.input.end(), 0.0);
            std::fill(channel.output.begin(), channel.output.end(), 0.0);
            std::fill(channel.history.begin(), channel.history.end(),
                      Complex{});
        }
        position_ = 0;
        newest_ = 0;
    }

    // `taps` has the kernel length that prepare() received.
    void setKernel(const double* const taps) noexcept {
        const std::size_t frame = 2 * part_;
        for (std::size_t p = 0; p < kParts; ++p) {
            Complex* const spectrum = kernel_.data() + p * frame;
            for (std::size_t i = 0; i < part_; ++i)
                spectrum[i] = taps[p * part_ + i];
            for (std::size_t i = part_; i < frame; ++i)
                spectrum[i] = 0.0;
            fft_.forward(spectrum);
        }
    }

    // Take one input sample for each channel and give one output sample
    // for each channel. The output is the convolution, delayed by latency().
    void process(const double* const input, double* const output) noexcept {
        for (std::size_t c = 0; c < kChannels; ++c) {
            channels_[c].input[part_ + position_] = input[c];
            output[c] = channels_[c].output[position_];
        }
        if (++position_ < part_)
            return;
        position_ = 0;
        newest_ = (newest_ + 1) % kParts;
        const std::size_t frame = 2 * part_;
        for (Channel& channel : channels_) {
            // The frame holds the previous block and the new block.
            Complex* const slot = channel.history.data() + newest_ * frame;
            for (std::size_t i = 0; i < frame; ++i)
                slot[i] = channel.input[i];
            fft_.forward(slot);
            std::fill(sum_.begin(), sum_.end(), Complex{});
            for (std::size_t p = 0; p < kParts; ++p) {
                const Complex* const past =
                    channel.history.data() +
                    ((newest_ + kParts - p) % kParts) * frame;
                const Complex* const spectrum = kernel_.data() + p * frame;
                for (std::size_t i = 0; i < frame; ++i)
                    sum_[i] += past[i] * spectrum[i];
            }
            fft_.inverse(sum_.data());
            // The second half of the result is free of wrap-around.
            for (std::size_t i = 0; i < part_; ++i) {
                channel.output[i] = sum_[part_ + i].real();
                channel.input[i] = channel.input[part_ + i];
            }
        }
    }

private:
    struct Channel {
        std::vector<double> input;
        std::vector<double> output;
        std::vector<Complex> history;
    };

    std::size_t part_ = 0;
    std::size_t position_ = 0;
    std::size_t newest_ = 0;
    Fft fft_;
    std::vector<Complex> kernel_;
    std::vector<Complex> sum_;
    Channel channels_[kChannels];
};

// A delay of a fixed number of samples.
class Delay {
public:
    void prepare(const std::size_t samples) {
        buffer_.assign(std::max<std::size_t>(samples, 1), 0.0);
        position_ = 0;
    }

    void reset() noexcept {
        std::fill(buffer_.begin(), buffer_.end(), 0.0);
        position_ = 0;
    }

    double process(const double input) noexcept {
        const double output = buffer_[position_];
        buffer_[position_] = input;
        if (++position_ == buffer_.size())
            position_ = 0;
        return output;
    }

private:
    std::vector<double> buffer_;
    std::size_t position_ = 0;
};

} // namespace monolizer::dsp
