#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "DistrhoPlugin.hpp"

#include "MonolizerDSP.hpp"
#include "MonolizerShared.hpp"
#include "Parameters.hpp"

START_NAMESPACE_DISTRHO

class MonolizerPlugin final : public monolizer::plugin::MonolizerPluginBase {
public:
    MonolizerPlugin()
        : MonolizerPluginBase(
              monolizer::plugin::kParameterCount,
              static_cast<std::uint32_t>(monolizer::plugin::kPrograms.size()),
              1) {
        for (std::uint32_t i = 0; i < monolizer::plugin::kParameterCount; ++i)
            parameters_[i].store(
                monolizer::plugin::kParameterSpecs[i].defaultValue,
                std::memory_order_relaxed);
        dsp_.setSampleRate(getSampleRate());
        dsp_.reset(parameterSnapshot());
    }

protected:
    const char* getLabel() const override { return "monolizer"; }
    const char* getDescription() const override {
        return "Makes the signal below a crossover frequency mono.";
    }
    const char* getMaker() const override { return "Helge Sverre"; }
    const char* getHomePage() const override { return "https://helgesver.re"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    std::uint32_t getVersion() const override { return d_version(0, 4, 0); }

    void initAudioPort(const bool input, const std::uint32_t index,
                       AudioPort& port) override {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
    }

    void initParameter(const std::uint32_t index,
                       Parameter& parameter) override {
        using namespace monolizer::plugin;
        if (index >= kParameterCount)
            return;

        if (index == kParameterBypass) {
            // The designation tells the host that this is the bypass
            // control. It sets the name, the symbol and the range.
            parameter.initDesignation(kParameterDesignationBypass);
            return;
        }

        const ParameterSpec& spec = kParameterSpecs[index];
        parameter.name = spec.name;
        parameter.symbol = spec.symbol;
        parameter.unit = spec.unit;
        parameter.ranges.min = spec.minimum;
        parameter.ranges.max = spec.maximum;
        parameter.ranges.def = spec.defaultValue;
        if (spec.automatable)
            parameter.hints |= kParameterIsAutomatable;
        if (spec.integer)
            parameter.hints |= kParameterIsInteger;
        if (spec.logarithmic)
            parameter.hints |= kParameterIsLogarithmic;
        if (index == kParameterMonitor)
            setEnumeration(parameter, kMonitorNames);
        else if (index == kParameterSource)
            setEnumeration(parameter, kSourceNames);
        else if (index == kParameterPhase)
            setEnumeration(parameter, kPhaseNames);
        else if (index == kParameterAutoFrequency) {
            parameter.hints |= kParameterIsBoolean;
            setEnumeration(parameter, kSwitchNames);
        }
    }

    void initProgramName(const std::uint32_t index,
                         String& programName) override {
        if (index < monolizer::plugin::kPrograms.size())
            programName = monolizer::plugin::kPrograms[index].name;
    }

    void loadProgram(const std::uint32_t index) override {
        using namespace monolizer::plugin;
        if (index >= kPrograms.size())
            return;
        for (std::uint32_t i = 0; i < kParameterCount; ++i) {
            // A program does not change Bypass.
            if (i != kParameterBypass)
                parameters_[i].store(kPrograms[index].values[i],
                                     std::memory_order_relaxed);
        }
    }

    void initState(const std::uint32_t index, State& state) override {
        if (index != 0)
            return;
        state.key = monolizer::plugin::kStateUiScale;
        state.label = "Editor size";
        state.defaultValue = "100";
    }

    String getState(const char* const key) const override {
        if (std::strcmp(key, monolizer::plugin::kStateUiScale) == 0)
            return String(uiScale_.load(std::memory_order_relaxed));
        return String();
    }

    void setState(const char* const key, const char* const value) override {
        if (std::strcmp(key, monolizer::plugin::kStateUiScale) != 0)
            return;
        const int scale = std::atoi(value);
        uiScale_.store(scale >= 150 ? (scale >= 200 ? 200 : 150) : 100,
                       std::memory_order_relaxed);
    }

    float getParameterValue(const std::uint32_t index) const override {
        if (index >= monolizer::plugin::kParameterCount)
            return 0.0f;
        return parameters_[index].load(std::memory_order_relaxed);
    }

    void setParameterValue(const std::uint32_t index,
                           const float value) override {
        if (index >= monolizer::plugin::kParameterCount)
            return;
        parameters_[index].store(
            monolizer::plugin::clampParameter(index, value),
            std::memory_order_relaxed);
    }

    void activate() override {
        dsp_.setSampleRate(getSampleRate());
        dsp_.reset(parameterSnapshot());
        reportLatency();
#ifdef MONOLIZER_PREVIEW
        previewFrame_ = 0;
#endif
    }

    void sampleRateChanged(const double sampleRate) override {
        dsp_.setSampleRate(sampleRate);
        dsp_.reset(parameterSnapshot());
    }

    void run(const float** inputs, float** outputs,
             const std::uint32_t frames) override {
        if (outputs == nullptr || outputs[0] == nullptr ||
            outputs[1] == nullptr)
            return;

        dsp_.setParameters(parameterSnapshot());
        reportLatency();

        // Measure only while an editor is open: its counter then changes
        // at least once in each second.
        const std::uint32_t beat =
            meters.heartbeat.load(std::memory_order_relaxed);
        if (beat != lastBeat_) {
            lastBeat_ = beat;
            sinceBeat_ = 0;
        } else if (sinceBeat_ < 0xffffffffu - frames) {
            sinceBeat_ += frames;
        }
        dsp_.setAnalysis(static_cast<double>(sinceBeat_) < getSampleRate());

        dsp_.beginBlock(frames);
        publishMeters();

        const float* const inputLeft =
            inputs != nullptr && inputs[0] != nullptr ? inputs[0] : nullptr;
        const float* const inputRight =
            inputs != nullptr && inputs[1] != nullptr ? inputs[1] : nullptr;

        for (std::uint32_t i = 0; i < frames; ++i) {
#ifdef MONOLIZER_PREVIEW
            // The preview program has no input. It plays a 55 Hz tone with a
            // 90 degree phase difference between left and right, and a
            // 660 Hz tone in the left channel only. With Mono at 100 % the
            // low tone moves to the centre and the high tone stays left.
            (void)inputLeft;
            (void)inputRight;
            const double sampleRate =
                getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
            const double phase = 6.2831853071795864769 *
                                 static_cast<double>(previewFrame_) / sampleRate;
#ifdef MONOLIZER_PREVIEW_SILENT
            // The screenshot build must not play the preview signal.
            const double level = 0.0;
#else
            const double level = 1.0;
#endif
            const double left = level * (0.20 * std::sin(55.0 * phase) +
                                         0.05 * std::sin(660.0 * phase));
            const double right = level * 0.20 * std::cos(55.0 * phase);
            ++previewFrame_;
#else
            const double left = inputLeft != nullptr ? inputLeft[i] : 0.0;
            const double right = inputRight != nullptr ? inputRight[i] : left;
#endif
            const monolizer::plugin::StereoSample output =
                dsp_.process({left, right});
            outputs[0][i] = monolizer::plugin::safeOutputSample(output.left);
            outputs[1][i] = monolizer::plugin::safeOutputSample(output.right);
        }
    }

private:
    template <std::size_t Size>
    static void setEnumeration(Parameter& parameter,
                               const std::array<const char*, Size>& names) {
        parameter.enumValues.count = static_cast<std::uint8_t>(Size);
        parameter.enumValues.restrictedMode = true;
        parameter.enumValues.values = new ParameterEnumerationValue[Size];
        for (std::size_t index = 0; index < Size; ++index) {
            parameter.enumValues.values[index].value =
                parameter.ranges.min + static_cast<float>(index);
            parameter.enumValues.values[index].label = names[index];
        }
    }

    void reportLatency() {
        const std::uint32_t latency = dsp_.latency();
        if (latency == reportedLatency_)
            return;
        reportedLatency_ = latency;
        setLatency(latency);
        meters.latency.store(latency, std::memory_order_relaxed);
    }

    void publishMeters() noexcept {
        const monolizer::dsp::Measurements& m = dsp_.measurements();
        for (std::size_t band = 0; band < monolizer::dsp::kBandCount; ++band) {
            meters.level[band].store(m.level[band], std::memory_order_relaxed);
            meters.widthIn[band].store(m.widthIn[band],
                                       std::memory_order_relaxed);
            meters.widthOut[band].store(m.widthOut[band],
                                        std::memory_order_relaxed);
        }
        meters.correlationIn.store(m.correlationIn, std::memory_order_relaxed);
        meters.correlationOut.store(m.correlationOut,
                                    std::memory_order_relaxed);
        meters.peak.store(m.peak, std::memory_order_relaxed);
        meters.frequency.store(static_cast<float>(dsp_.frequency()),
                               std::memory_order_relaxed);
    }

    monolizer::plugin::MonolizerDSP::Parameters
    parameterSnapshot() const noexcept {
        monolizer::plugin::MonolizerDSP::Parameters result{};
        for (std::uint32_t i = 0; i < monolizer::plugin::kParameterCount; ++i)
            result[i] = parameters_[i].load(std::memory_order_relaxed);
        return result;
    }

    std::array<std::atomic<float>, monolizer::plugin::kParameterCount>
        parameters_;
    monolizer::plugin::MonolizerDSP dsp_;
    std::atomic<int> uiScale_{100};
    std::uint32_t reportedLatency_ = 0;
    std::uint32_t lastBeat_ = 0;
    std::uint32_t sinceBeat_ = 0xffffffffu;
#ifdef MONOLIZER_PREVIEW
    std::uint64_t previewFrame_ = 0;
#endif

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonolizerPlugin)
};

Plugin* createPlugin() { return new MonolizerPlugin(); }

END_NAMESPACE_DISTRHO
