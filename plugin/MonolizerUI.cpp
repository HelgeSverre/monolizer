#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "MonolizerShared.hpp"
#include "MonolizerUIDisplay.hpp"
#include "MonolizerUIModel.hpp"
#include "Parameters.hpp"
#include "linear_phase.h"
#include "ui/UIComponents.hpp"

START_NAMESPACE_DISTRHO

namespace {

namespace model = monolizer::ui;
namespace display = monolizer::ui::display;
using namespace monolizer::plugin;
using monolizer::dsp::kBandCount;
using monolizer::ui::shared::alpha;
using monolizer::ui::shared::Color;
using monolizer::ui::shared::kAccent;
using monolizer::ui::shared::kFooter;
using monolizer::ui::shared::kInk;
using monolizer::ui::shared::kLogo;
using monolizer::ui::shared::KnobStyle;
using monolizer::ui::shared::kValue;
using Rect = monolizer::ui::shared::Rect;

// One particle of the visualizer. The values are fixed; the time moves the
// particle along the axis and around it.
struct Particle {
    float start;  // position along the axis at time 0, 0 to 1
    float speed;  // axis lengths for each second
    float radius; // share of the body radius, 0 to 1
    float angle;  // around the axis at time 0
    float spin;   // radians for each second
};

// The measurements that the editor draws. `live` is false when the host
// gives no access to the plugin instance.
struct Meters {
    std::array<float, kBandCount> level{};
    std::array<float, kBandCount> widthIn{};
    std::array<float, kBandCount> widthOut{};
    float correlationIn = 1.0f;
    float correlationOut = 1.0f;
    float peak = 0.0f;
    float frequency = 120.0f;
    std::uint32_t latency = 0;
    bool live = false;

    bool signal() const noexcept {
        return live && peak > static_cast<float>(display::kSilence);
    }
};

// A typed value. It belongs to one parameter, or to none.
struct Entry {
    int parameter = -1;
    char text[16]{};
    std::size_t length = 0;

    bool active() const noexcept { return parameter >= 0; }
    void begin(const int index) noexcept {
        parameter = index;
        length = 0;
        text[0] = 0;
    }
    void end() noexcept { parameter = -1; }
    void add(const char character) noexcept {
        if (length + 1 < sizeof(text)) {
            text[length++] = character;
            text[length] = 0;
        }
    }
    void erase() noexcept {
        if (length > 0)
            text[--length] = 0;
    }
};

constexpr std::size_t kParticleCount = 420;
// The body radius is sampled at this many steps along the axis.
constexpr std::size_t kRadiusSteps = 96;
constexpr int kRingCount = 30;
constexpr int kRingSegments = 40;
constexpr int kSpokeCount = 16;
// The particles are drawn in this many steps of brightness.
constexpr int kShades = 4;
constexpr double kTwoPi = 6.283185307179586;

} // namespace

class MonolizerUI final : public monolizer::ui::shared::Canvas {
public:
    MonolizerUI()
        : Canvas(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT,
                 model::kWidth, model::kHeight) {
        for (std::uint32_t i = 0; i < kParameterCount; ++i)
            parameters_[i] = kParameterSpecs[i].defaultValue;

        // The plugin instance, when the host runs the editor in the process
        // of the plugin.
        if (void* const instance = getPluginInstancePointer())
            source_ = &static_cast<MonolizerPluginBase*>(
                           static_cast<Plugin*>(instance))
                           ->meters;

        // A fixed pseudo-random set, so every window shows the same cloud.
        std::uint32_t random = 0x2545f491u;
        const auto next = [&random]() noexcept {
            random = random * 1664525u + 1013904223u;
            return static_cast<float>((random >> 8) & 0xffffu) / 65535.0f;
        };
        for (Particle& particle : particles_) {
            particle.start = next();
            particle.speed = 0.015f + 0.045f * next();
            // The square root spreads the particles evenly over the disc.
            particle.radius = std::sqrt(next());
            particle.angle = 6.2831853f * next();
            particle.spin = (next() - 0.5f) * 0.9f;
        }
    }

protected:
    void parameterChanged(const std::uint32_t index,
                          const float value) override {
        if (index >= kParameterCount)
            return;
        const float clamped = clampParameter(index, value);
        if (parameters_[index] == clamped)
            return;
        parameters_[index] = clamped;
        repaint();
    }

    void programLoaded(const std::uint32_t index) override {
        if (index >= kPrograms.size())
            return;
        for (std::uint32_t i = 0; i < kParameterCount; ++i) {
            if (i != kParameterBypass)
                parameters_[i] = kPrograms[index].values[i];
        }
        program_ = static_cast<int>(index);
        repaint();
    }

    void stateChanged(const char* const key, const char* const value) override {
        if (std::strcmp(key, kStateUiScale) == 0)
            applyScale(model::validScale(std::atoi(value)));
    }

    void sampleRateChanged(double) override { repaint(); }

    // The editor draws again only when the picture changes: while there is
    // a signal, the particles move. In silence the window stays as it is.
    void onIdle() override {
        if (capturing())
            return;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed =
            std::chrono::duration<double>(now - lastIdle_).count();
        lastIdle_ = now;
        if (source_ != nullptr)
            source_->heartbeat.fetch_add(1, std::memory_order_relaxed);

        const Meters next = readMeters();
        const bool changed =
            next.signal() != meters_.signal() ||
            next.latency != meters_.latency ||
            std::abs(next.frequency - meters_.frequency) > 0.5f ||
            std::abs(next.correlationIn - meters_.correlationIn) > 0.005f ||
            std::abs(next.correlationOut - meters_.correlationOut) > 0.005f;
        meters_ = next;
        if (meters_.signal()) {
            time_ += std::min(elapsed, 0.1);
            repaint();
        } else if (changed) {
            repaint();
        }
    }

    void onNanoDisplay() override {
        beginLogicalFrame();
        drawSurface();
        boldLabel(model::kWidth * 0.5f, model::kLogoY, "Monolizer", 32.0f,
                  kLogo);
        drawHeaderButtons();
        drawVisualizer();
        for (std::size_t slot = 0; slot < model::kKnobCount; ++slot)
            drawControl(slot);
        drawOptions();
        drawFooterLine();
        endLogicalFrame();
    }

    bool onMouse(const MouseEvent& event) override {
        if (event.button != 1)
            return false;
        const double x = logicalX(event.pos.getX());
        const double y = logicalY(event.pos.getY());
        if (!event.press)
            return endDrags();

        const model::Hit hit = model::hitTest(x, y);
        // A click outside the value field takes the typed value.
        if (entry_.active() &&
            !(hit.target == model::Target::Value &&
              hit.parameter == entry_.parameter))
            commitEntry();

        const bool doubleClick =
            hit.target == lastClickTarget_ &&
            hit.parameter == lastClickParameter_ && event.time != 0 &&
            lastClickTime_ != 0 && event.time - lastClickTime_ <= 350;
        lastClickTarget_ = hit.target;
        lastClickParameter_ = hit.parameter;
        lastClickTime_ = event.time;

        switch (hit.target) {
        case model::Target::None:
            return false;
        case model::Target::Bypass:
        case model::Target::Pill: {
            const auto index = static_cast<std::uint32_t>(hit.parameter);
            setParameter(index, model::nextChoice(index, parameters_[index]));
            return true;
        }
        case model::Target::Program:
            loadNextProgram();
            return true;
        case model::Target::Scale:
            setScale(model::nextScale(scale_));
            return true;
        case model::Target::Visualizer:
            pad_.active = true;
            pad_.x = x;
            pad_.y = y;
            pad_.frequency = parameters_[kParameterFrequency];
            pad_.mono = parameters_[kParameterMono];
            editParameter(kParameterFrequency, true);
            editParameter(kParameterMono, true);
            repaint();
            return true;
        case model::Target::Value:
        case model::Target::Knob:
            break;
        }

        const auto index = static_cast<std::uint32_t>(hit.parameter);
        focused_ = hit.parameter;
        if (doubleClick) {
            lastClickParameter_ = -2;
            if (hit.target == model::Target::Value) {
                entry_.begin(hit.parameter);
            } else {
                setParameter(index, kParameterSpecs[index].defaultValue);
            }
            repaint();
            return true;
        }
        if (entry_.active())
            return true;
        // A drag moves the position of the knob, so Frequency changes in
        // equal steps of pitch.
        drag_.begin(hit.parameter, x, y,
                    normaliseParameter(index, parameters_[index]));
        editParameter(index, true);
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& event) override {
        if (capturing())
            return false;
        const double x = logicalX(event.pos.getX());
        const double y = logicalY(event.pos.getY());
        const bool fine = (event.mod & DGL_NAMESPACE::kModifierShift) != 0;
        if (drag_.active()) {
            const auto index = static_cast<std::uint32_t>(drag_.parameter());
            setParameter(index,
                         denormaliseParameter(
                             index, drag_.valueAt(x, y, 0.0f, 1.0f,
                                                  fine ? 800.0 : 200.0)),
                         false);
            return true;
        }
        if (pad_.active) {
            // Left and right move the crossover frequency with the pointer.
            // Up and down set Mono.
            const double slow = fine ? 0.25 : 1.0;
            const double unit = visualizerUnit();
            if (!autoOn())
                setParameter(
                    kParameterFrequency,
                    static_cast<float>(display::dragFrequency(
                        pad_.frequency, slow * (x - pad_.x) / unit)),
                    false);
            setParameter(kParameterMono,
                         model::dragMono(pad_.mono, slow * (y - pad_.y)),
                         false);
            return true;
        }
        const model::Hit next = model::hitTest(x, y);
        if (next.target != hovered_.target ||
            next.parameter != hovered_.parameter) {
            hovered_ = next;
            repaint();
        }
        return next.target != model::Target::None;
    }

    bool onScroll(const ScrollEvent& event) override {
        const model::Hit hit = model::hitTest(logicalX(event.pos.getX()),
                                              logicalY(event.pos.getY()));
        int parameter = -1;
        if (hit.target == model::Target::Visualizer)
            parameter = kParameterKnee;
        else if (hit.target == model::Target::Knob ||
                 hit.target == model::Target::Value)
            parameter = hit.parameter;
        if (parameter < 0)
            return false;
        const auto index = static_cast<std::uint32_t>(parameter);
        const bool fine = (event.mod & DGL_NAMESPACE::kModifierShift) != 0;
        const float steps =
            scroll_.steps(parameter, event.delta.getY() * (fine ? 0.25 : 1.0),
                          kParameterSpecs[index].integer);
        if (focused_ != parameter) {
            focused_ = parameter;
            repaint();
        }
        if (steps != 0.0f)
            nudge(index, steps);
        return true;
    }

    bool onKeyboard(const KeyboardEvent& event) override {
        if (entry_.active()) {
            // The value field takes every key, so a host shortcut does not
            // run while the user types.
            if (!event.press)
                return true;
            if (event.key == DGL_NAMESPACE::kKeyEnter) {
                commitEntry();
            } else if (event.key == DGL_NAMESPACE::kKeyEscape) {
                entry_.end();
            } else if (event.key == DGL_NAMESPACE::kKeyBackspace ||
                       event.key == DGL_NAMESPACE::kKeyDelete) {
                entry_.erase();
            }
            repaint();
            return true;
        }
        if (!event.press || focused_ < 0)
            return false;
        float steps = 0.0f;
        switch (event.key) {
        case DGL_NAMESPACE::kKeyUp:
        case DGL_NAMESPACE::kKeyRight:
            steps = 1.0f;
            break;
        case DGL_NAMESPACE::kKeyDown:
        case DGL_NAMESPACE::kKeyLeft:
            steps = -1.0f;
            break;
        default:
            return false;
        }
        const auto index = static_cast<std::uint32_t>(focused_);
        if ((event.mod & DGL_NAMESPACE::kModifierShift) != 0 &&
            !kParameterSpecs[index].integer)
            steps *= 10.0f;
        nudge(index, steps);
        return true;
    }

    bool onCharacterInput(const CharacterInputEvent& event) override {
        if (!entry_.active())
            return false;
        if (model::entryCharacter(event.character)) {
            entry_.add(static_cast<char>(event.character));
            repaint();
        }
        return true;
    }

#ifdef MONOLIZER_UI_CAPTURE
    std::size_t captureStateCount() const override { return 4; }
    const char* captureStateName(const std::size_t state) const override {
        switch (state) {
        case 0:
            return "monolizer";
        case 1:
            return "monolizer-partial";
        case 2:
            return "monolizer-soft-knee";
        default:
            return "monolizer-options";
        }
    }
    void applyCaptureState(const std::size_t state) override {
        for (std::uint32_t i = 0; i < kParameterCount; ++i)
            parameters_[i] = kParameterSpecs[i].defaultValue;
        hovered_ = {model::Target::None, -1};
        focused_ = -1;
        program_ = 0;
        entry_.end();
        time_ = 0.0;
        if (state == 1) {
            parameters_[kParameterFrequency] = 300.0f;
            parameters_[kParameterKnee] = 0.0f;
            parameters_[kParameterMono] = 60.0f;
            program_ = -1;
        } else if (state == 2) {
            parameters_[kParameterFrequency] = 700.0f;
            parameters_[kParameterKnee] = 1.0f;
            parameters_[kParameterMonitor] = kMonitorRemoved;
            program_ = -1;
        } else if (state == 3) {
            parameters_[kParameterFrequency] = 150.0f;
            parameters_[kParameterKnee] = 0.15f;
            parameters_[kParameterPhase] = kPhaseLinear;
            parameters_[kParameterAutoFrequency] = 1.0f;
            parameters_[kParameterSource] = kSourceLeft;
            parameters_[kParameterLowGain] = 2.0f;
            parameters_[kParameterHighWidth] = 150.0f;
            program_ = -1;
            entry_.begin(kParameterHighWidth);
            entry_.add('1');
            entry_.add('5');
            entry_.add('0');
        }
        meters_ = demoMeters(state);
    }

    // The screenshot build has no signal. It shows a fixed spectrum that
    // the settings of the state narrow.
    Meters demoMeters(const std::size_t state) const {
        Meters result;
        result.live = true;
        const display::Settings settings = currentSettings(false);
        for (std::size_t band = 0; band < kBandCount; ++band) {
            const double centre = monolizer::dsp::bandCentre(band);
            result.level[band] = static_cast<float>(
                0.30 * std::pow(2.0, -0.16 * static_cast<double>(band)) *
                (0.75 + 0.25 * std::sin(1.9 * static_cast<double>(band))));
            result.widthIn[band] = static_cast<float>(
                0.62 + 0.22 * std::sin(0.8 * static_cast<double>(band) + 0.4));
            result.widthOut[band] = static_cast<float>(std::min(
                1.0, result.widthIn[band] *
                         display::stereoWidth(centre, settings, 48000.0)));
            result.peak = std::max(result.peak, result.level[band]);
        }
        result.correlationIn = 0.31f;
        result.correlationOut =
            1.0f - 0.69f * (1.0f - parameters_[kParameterMono] / 100.0f);
        result.frequency = state == 3 ? 96.0f : parameters_[kParameterFrequency];
        result.latency = state == 3 ? 4608 : 0;
        return result;
    }
#endif

private:
    struct Pad {
        bool active = false;
        double x = 0.0;
        double y = 0.0;
        float frequency = 0.0f;
        float mono = 0.0f;
    };

    bool autoOn() const noexcept {
        return parameters_[kParameterAutoFrequency] >= 0.5f;
    }

    void setParameter(const std::uint32_t index, const float value,
                      const bool bracketEdit = true) {
        const float clamped = clampParameter(index, value);
        if (clamped == parameters_[index])
            return;
        if (bracketEdit)
            editParameter(index, true);
        parameters_[index] = clamped;
        setParameterValue(index, clamped);
        if (bracketEdit)
            editParameter(index, false);
        // The settings are no longer those of a program.
        if (index != kParameterBypass && index != kParameterMonitor)
            program_ = -1;
        repaint();
    }

    // One step is 1 % of the travel of a knob.
    void nudge(const std::uint32_t index, const float steps) {
        if (kParameterSpecs[index].integer) {
            setParameter(index, parameters_[index] + steps);
            return;
        }
        setParameter(index,
                     denormaliseParameter(
                         index, normaliseParameter(index, parameters_[index]) +
                                    steps / 100.0f));
    }

    bool endDrags() {
        if (drag_.active()) {
            editParameter(static_cast<std::uint32_t>(drag_.parameter()), false);
            drag_.end();
            repaint();
            return true;
        }
        if (pad_.active) {
            editParameter(kParameterFrequency, false);
            editParameter(kParameterMono, false);
            pad_.active = false;
            repaint();
            return true;
        }
        return false;
    }

    void commitEntry() {
        if (!entry_.active())
            return;
        const auto index = static_cast<std::uint32_t>(entry_.parameter);
        float value = 0.0f;
        if (model::parseValue(index, entry_.text, value))
            setParameter(index, value);
        entry_.end();
        repaint();
    }

    void loadNextProgram() {
        const int next = program_ < 0
                             ? 0
                             : (program_ + 1) % static_cast<int>(kPrograms.size());
        for (std::uint32_t i = 0; i < kParameterCount; ++i) {
            if (i != kParameterBypass)
                setParameter(i, kPrograms[static_cast<std::size_t>(next)].values[i]);
        }
        program_ = next;
        repaint();
    }

    // The user selected a size: keep it in the plugin state and apply it.
    void setScale(const int percent) {
        char value[8]{};
        std::snprintf(value, sizeof(value), "%d", percent);
        setState(kStateUiScale, value);
        applyScale(percent);
    }

    void applyScale(const int percent) {
        if (percent == scale_ || capturing())
            return;
        // The window size is in pixels. The number of pixels for one unit
        // comes from the current size, because the window can be on a
        // display with another scale than the one it opened on.
        const double pixels =
            static_cast<double>(getWidth()) / (model::kWidth * scale_ / 100.0);
        scale_ = percent;
        const double factor = pixels * percent / 100.0;
        setSize(static_cast<uint>(model::kWidth * factor + 0.5),
                static_cast<uint>(model::kHeight * factor + 0.5));
        repaint();
    }

    double hostSampleRate() const {
#ifdef MONOLIZER_UI_CAPTURE
        // A screenshot must not depend on the audio device of the machine.
        return 48000.0;
#else
        const double rate = getSampleRate();
        return rate > 1000.0 ? rate : 48000.0;
#endif
    }

    Meters readMeters() const {
        Meters result;
        if (source_ == nullptr)
            return result;
        result.live = true;
        for (std::size_t band = 0; band < kBandCount; ++band) {
            result.level[band] =
                source_->level[band].load(std::memory_order_relaxed);
            result.widthIn[band] =
                source_->widthIn[band].load(std::memory_order_relaxed);
            result.widthOut[band] =
                source_->widthOut[band].load(std::memory_order_relaxed);
        }
        result.correlationIn =
            source_->correlationIn.load(std::memory_order_relaxed);
        result.correlationOut =
            source_->correlationOut.load(std::memory_order_relaxed);
        result.peak = source_->peak.load(std::memory_order_relaxed);
        result.frequency = source_->frequency.load(std::memory_order_relaxed);
        result.latency = source_->latency.load(std::memory_order_relaxed);
        return result;
    }

    // The crossover frequency that the processor uses now. With Auto
    // Frequency on, it comes from the processor.
    float liveFrequency() const noexcept {
        if (autoOn() && meters_.live)
            return clampParameter(kParameterFrequency, meters_.frequency);
        return parameters_[kParameterFrequency];
    }

    display::Settings currentSettings(const bool live = true) const noexcept {
        return {live ? liveFrequency() : parameters_[kParameterFrequency],
                parameters_[kParameterKnee], parameters_[kParameterMono],
                parameters_[kParameterLowGain],
                parameters_[kParameterHighWidth]};
    }

    // One unit of the visualizer projection in logical pixels.
    static float visualizerUnit() noexcept {
        return model::visualizerRect().width * 0.40f;
    }

    void drawHeaderButtons() {
        // Bypass: a round button with a power symbol.
        const Rect b = model::bypassRect();
        const bool bypassed = parameters_[kParameterBypass] >= 0.5f;
        const float cx = b.centreX();
        const float cy = b.centreY();
        const float radius = b.width * 0.5f;
        if (bypassed) {
            beginPath();
            circle(cx, cy, radius);
            fillPaint(boxGradient(b.x + 2.5f, b.y + 2.5f, b.width, b.height,
                                  radius, 6.0f, Color(214, 214, 214),
                                  Color(160, 160, 160)));
            fill();
        } else {
            drawRaisedShadows(b, radius, 3.0f, 7.0f);
            beginPath();
            circle(cx, cy, radius);
            fillColor(hovered_.target == model::Target::Bypass
                          ? Color(231, 231, 231)
                          : monolizer::ui::shared::kSurface);
            fill();
        }
        const Color symbol = bypassed ? Color(160, 160, 160) : kLogo;
        beginPath();
        arc(cx, cy + 0.5f, 6.0f, -0.25f * 3.14159265f, 1.25f * 3.14159265f, CW);
        strokeWidth(1.8f);
        lineCap(ROUND);
        strokeColor(symbol);
        stroke();
        beginPath();
        moveTo(cx, cy - 7.0f);
        lineTo(cx, cy - 1.0f);
        stroke();
        lineCap(BUTT);

        drawPill(model::programRect(),
                 program_ >= 0
                     ? kPrograms[static_cast<std::size_t>(program_)].name
                     : "Custom",
                 false, hovered_.target == model::Target::Program, 12.0f);
        char size[8]{};
        std::snprintf(size, sizeof(size), "%d%%", scale_);
        drawPill(model::scaleRect(), size, false,
                 hovered_.target == model::Target::Scale, 12.0f);
    }

    void drawValue(const std::uint32_t index, const float cx, const float cy,
                   const float size) {
        if (entry_.parameter == static_cast<int>(index)) {
            drawEntry(model::valueRect(index), entry_.text, size);
            return;
        }
        char value[40]{};
        if (index == kParameterFrequency && autoOn()) {
            std::snprintf(value, sizeof(value), "auto %.0f Hz",
                          static_cast<double>(liveFrequency()));
        } else {
            model::formatValue(index, parameters_[index], value, sizeof(value));
        }
        label(cx, cy, value, size, kValue);
    }

    KnobStyle knobStyle(const std::uint32_t index) const noexcept {
        const int parameter = static_cast<int>(index);
        KnobStyle style;
        style.active = drag_.parameter() == parameter;
        style.highlighted =
            hovered_.parameter == parameter &&
            (hovered_.target == model::Target::Knob ||
             hovered_.target == model::Target::Value);
        style.focused = focused_ == parameter;
        style.defaultValue =
            normaliseParameter(index, kParameterSpecs[index].defaultValue);
        return style;
    }

    void drawControl(const std::size_t slot) {
        const std::uint32_t index = model::kKnobParameters[slot];
        const float cx = model::knobCentreX(slot);
        KnobStyle style = knobStyle(index);
        float value = parameters_[index];
        if (index == kParameterFrequency && autoOn()) {
            // The knob follows the processor and does not set the value.
            style.dimmed = true;
            value = liveFrequency();
        }
        drawKnob(cx, model::knobCentreY(), model::kKnobRadius,
                 normaliseParameter(index, value), style);
        boldLabel(cx, model::captionY(), model::kKnobCaptions[slot], 16.0f,
                  kInk);
        drawValue(index, cx, model::valueY(), 14.4f);
    }

    void drawOptions() {
        for (std::size_t slot = 0; slot < model::kMiniCount; ++slot) {
            const std::uint32_t index = model::kMiniParameters[slot];
            const float cx = model::miniCentreX(slot);
            drawKnob(cx, model::miniCentreY(), model::kMiniRadius,
                     normaliseParameter(index, parameters_[index]),
                     knobStyle(index));
            boldLabel(cx, model::optionCaptionY(), model::kMiniCaptions[slot],
                      10.5f, kInk);
            drawValue(index, cx, model::optionValueY(), 11.5f);
        }
        for (std::size_t slot = 0; slot < model::kPillCount; ++slot) {
            const std::uint32_t index = model::kPillParameters[slot];
            const Rect r = model::pillRect(slot);
            char value[40]{};
            model::formatValue(index, parameters_[index], value, sizeof(value));
            drawPill(r, value,
                     parameters_[index] != kParameterSpecs[index].defaultValue,
                     hovered_.target == model::Target::Pill &&
                         hovered_.parameter == static_cast<int>(index));
            boldLabel(r.centreX(), model::optionCaptionY(),
                      model::kPillCaptions[slot], 10.5f, kInk);
        }
    }

    // The footer names the plugin. It reports a state that changes what the
    // user hears: Bypass, the Removed monitor, and the latency.
    void drawFooterLine() {
        char text[80]{};
        bool notice = true;
        if (parameters_[kParameterBypass] >= 0.5f) {
            std::snprintf(text, sizeof(text), "Bypassed");
        } else if (static_cast<int>(parameters_[kParameterMonitor]) ==
                   kMonitorRemoved) {
            std::snprintf(text, sizeof(text),
                          "Listening to the removed side signal");
        } else if (static_cast<int>(parameters_[kParameterPhase]) ==
                   kPhaseLinear) {
            // Without access to the processor, compute the latency.
            const double rate = hostSampleRate();
            const std::uint32_t latency =
                meters_.live && meters_.latency > 0
                    ? meters_.latency
                    : static_cast<std::uint32_t>(
                          monolizer::dsp::kernelLengthFor(rate) * 9 / 16);
            model::formatLatency(latency, rate, text, sizeof(text));
        } else {
            notice = false;
            std::snprintf(text, sizeof(text),
                          "Monolizer v0.4 - Turn your bass mono!");
        }
        label(model::kWidth * 0.5f, model::kFooterY, text, 12.8f,
              notice ? kInk : kFooter);
    }

    // The correlation of left and right below the crossover frequency, for
    // the input and the output. The bar runs from -1 at the left to +1 at
    // the right.
    void drawCorrelation(const Rect& r) {
        const float x = r.x + 16.0f;
        const float y = r.y + 18.0f;
        label(x, y, "LOW-END CORRELATION", 9.5f, alpha(kAccent, 0.6f),
              ALIGN_LEFT | ALIGN_MIDDLE);
        const bool shown = meters_.signal();
        const float values[2] = {meters_.correlationIn,
                                 meters_.correlationOut};
        const char* const names[2] = {"IN", "OUT"};
        for (int row = 0; row < 2; ++row) {
            const float cy = y + 16.0f + 13.0f * static_cast<float>(row);
            const float left = x + 26.0f;
            const float width = 104.0f;
            const float centre = left + width * 0.5f;
            label(x, cy, names[row], 9.5f, Color(255, 255, 255, 0.55f),
                  ALIGN_LEFT | ALIGN_MIDDLE);
            beginPath();
            roundedRect(left, cy - 2.0f, width, 4.0f, 2.0f);
            fillColor(Color(255, 255, 255, 0.10f));
            fill();
            char number[12]{};
            if (shown) {
                const float value = std::clamp(values[row], -1.0f, 1.0f);
                const float end = centre + value * width * 0.5f;
                beginPath();
                roundedRect(std::min(centre, end), cy - 2.0f,
                            std::max(1.5f, std::abs(end - centre)), 4.0f, 2.0f);
                // A negative correlation loses level in mono.
                fillColor(value < 0.0f
                              ? Color(255, 118, 96)
                              : row == 0 ? Color(255, 255, 255, 0.62f)
                                         : kAccent);
                fill();
                std::snprintf(number, sizeof(number), "%+.2f",
                              static_cast<double>(value));
            } else {
                std::snprintf(number, sizeof(number), "--");
            }
            beginPath();
            rect(centre - 0.5f, cy - 4.0f, 1.0f, 8.0f);
            fillColor(Color(255, 255, 255, 0.35f));
            fill();
            label(left + width + 8.0f, cy, number, 9.5f,
                  Color(255, 255, 255, 0.7f), ALIGN_LEFT | ALIGN_MIDDLE);
        }
    }

    // The visualizer: a wireframe body along the frequency axis, low
    // frequencies at the left. It is a thin tube where the output is mono
    // and opens to the full radius where the stereo image is unchanged.
    //
    // With a signal, the picture also shows the measurements. A white ring
    // for each band is the stereo width of the input. The particles fill
    // the stereo width of the output, and a louder band is brighter.
    void drawVisualizer() {
        const Rect r = model::visualizerRect();
        drawWindow(r, 10.0f);

        const display::Settings settings = currentSettings();
        const double sampleRate = hostSampleRate();
        // The corner frequencies are the same for every point of the body.
        const monolizer::dsp::Tuning tuning = monolizer::dsp::tune(
            settings.cutoff, settings.knee, sampleRate);
        const monolizer::dsp::WidthSettings widths =
            display::widthSettings(settings);
        std::array<double, kRadiusSteps + 1> radius{};
        for (std::size_t i = 0; i <= kRadiusSteps; ++i)
            radius[i] = display::bodyRadius(
                static_cast<double>(i) / kRadiusSteps, tuning, widths,
                sampleRate);
        const auto radiusAt = [&radius](const double position) noexcept {
            const double scaled =
                std::clamp(position, 0.0, 1.0) * kRadiusSteps;
            const auto low = std::min(static_cast<std::size_t>(scaled),
                                      kRadiusSteps - 1);
            const double share = scaled - static_cast<double>(low);
            return radius[low] + (radius[low + 1] - radius[low]) * share;
        };

        const float unit = visualizerUnit();
        // The near end of the body is larger, so the axis sits left of the
        // centre to balance the picture.
        const float cx = r.centreX() - 26.0f;
        const float cy = r.centreY() + 4.0f;
        const auto toScreen = [=](const display::Projected& p, float& x,
                                  float& y) noexcept {
            x = cx + static_cast<float>(p.x) * unit;
            y = cy + static_cast<float>(p.y) * unit;
        };
        const auto ringPath = [&](const double position, const double size) {
            beginPath();
            for (int i = 0; i <= kRingSegments; ++i) {
                float x = 0.0f;
                float y = 0.0f;
                toScreen(display::project(position, size,
                                          kTwoPi * i / kRingSegments),
                         x, y);
                if (i == 0)
                    moveTo(x, y);
                else
                    lineTo(x, y);
            }
        };

        save();
        intersectScissor(r.x, r.y, r.width, r.height);

        // The wireframe is drawn in two passes: the half behind the axis,
        // faint, and then the half in front of it.
        for (const bool front : {false, true}) {
            beginPath();
            const auto segment = [&](const double p0, const double r0,
                                     const double a0, const double p1,
                                     const double r1, const double a1) {
                const display::Projected from = display::project(p0, r0, a0);
                const display::Projected to = display::project(p1, r1, a1);
                const double axis =
                    display::project((p0 + p1) * 0.5, 0.0, 0.0).depth;
                if (((from.depth + to.depth) * 0.5 >= axis) != front)
                    return;
                float x0 = 0.0f;
                float y0 = 0.0f;
                float x1 = 0.0f;
                float y1 = 0.0f;
                toScreen(from, x0, y0);
                toScreen(to, x1, y1);
                moveTo(x0, y0);
                lineTo(x1, y1);
            };
            for (int ring = 0; ring <= kRingCount; ++ring) {
                const double position = static_cast<double>(ring) / kRingCount;
                const double size = radiusAt(position);
                for (int i = 0; i < kRingSegments; ++i)
                    segment(position, size, kTwoPi * i / kRingSegments,
                            position, size,
                            kTwoPi * (i + 1) / kRingSegments);
            }
            for (int spoke = 0; spoke < kSpokeCount; ++spoke) {
                const double angle = kTwoPi * spoke / kSpokeCount;
                for (std::size_t i = 0; i < kRadiusSteps; ++i)
                    segment(static_cast<double>(i) / kRadiusSteps, radius[i],
                            angle, static_cast<double>(i + 1) / kRadiusSteps,
                            radius[i + 1], angle);
            }
            strokeWidth(1.0f);
            strokeColor(alpha(kAccent, front ? 0.62f : 0.20f));
            stroke();
        }

        const bool signal = meters_.signal();

        // The stereo width of the input: one white ring for each band that
        // has a signal.
        if (signal) {
            for (std::size_t band = 0; band < kBandCount; ++band) {
                const double shade = display::brightness(meters_.level[band]);
                if (shade < 0.05)
                    continue;
                ringPath(display::positionOf(monolizer::dsp::bandCentre(band)),
                         display::radiusForWidth(meters_.widthIn[band]));
                strokeWidth(1.2f);
                strokeColor(Color(255, 255, 255,
                                  static_cast<float>(0.10 + 0.34 * shade)));
                stroke();
            }
        }

        // A brighter ring marks the crossover frequency.
        const double crossover = display::positionOf(settings.cutoff);
        ringPath(crossover, radiusAt(crossover));
        strokeWidth(5.0f);
        strokeColor(alpha(kAccent, pad_.active ? 0.34f : 0.18f));
        stroke();
        strokeWidth(1.8f);
        strokeColor(Color(214, 252, 255));
        stroke();

        // The particles, in two passes by depth. Without a signal they fill
        // the body and do not move. With a signal they fill the measured
        // width of the output, and the level of the band sets the shade.
        for (const bool front : {false, true}) {
            for (int shade = 0; shade < kShades; ++shade) {
                beginPath();
                bool any = false;
                for (const Particle& particle : particles_) {
                    const double travelled =
                        particle.start + particle.speed * time_;
                    const double position = travelled - std::floor(travelled);
                    double reach = radiusAt(position);
                    int level = 1;
                    if (signal) {
                        reach = display::radiusForWidth(
                            display::bandValueAt(position, meters_.widthOut));
                        level = std::min(
                            kShades - 1,
                            static_cast<int>(
                                display::brightness(display::bandValueAt(
                                    position, meters_.level)) *
                                kShades));
                    }
                    if (level != shade)
                        continue;
                    const display::Projected p = display::project(
                        position, particle.radius * reach,
                        particle.angle + particle.spin * time_);
                    if ((p.depth >=
                         display::project(position, 0.0, 0.0).depth) != front)
                        continue;
                    float x = 0.0f;
                    float y = 0.0f;
                    toScreen(p, x, y);
                    const float size = front ? 1.8f : 1.3f;
                    rect(x - size * 0.5f, y - size * 0.5f, size, size);
                    any = true;
                }
                if (!any)
                    continue;
                const float strength =
                    0.22f + 0.78f * static_cast<float>(shade) / (kShades - 1);
                fillColor(Color(255, 255, 255,
                                (front ? 0.95f : 0.48f) * strength));
                fill();
            }
        }

        // The two ends of the axis.
        label(r.x + 16.0f, r.bottom() - 16.0f, "20 Hz", 11.0f,
              alpha(kAccent, 0.55f), ALIGN_LEFT | ALIGN_MIDDLE);
        label(r.right() - 16.0f, r.bottom() - 16.0f, "5 kHz", 11.0f,
              alpha(kAccent, 0.55f), ALIGN_RIGHT | ALIGN_MIDDLE);
        drawCorrelation(r);
        // The values that a drag in the visualizer sets.
        if (pad_.active) {
            char text[48]{};
            std::snprintf(text, sizeof(text), "%.0f Hz   %.0f%%",
                          static_cast<double>(settings.cutoff),
                          static_cast<double>(settings.mono));
            label(r.right() - 16.0f, r.y + 18.0f, text, 11.0f,
                  Color(255, 255, 255, 0.85f), ALIGN_RIGHT | ALIGN_MIDDLE);
        }
        restore();
    }

    std::array<float, kParameterCount> parameters_{};
    std::array<Particle, kParticleCount> particles_{};
    monolizer::ui::shared::VerticalDrag drag_;
    monolizer::ui::shared::ScrollAccumulator scroll_;
    Pad pad_;
    Entry entry_;
    Meters meters_;
    MeterData* source_ = nullptr;
    std::chrono::steady_clock::time_point lastIdle_ =
        std::chrono::steady_clock::now();
    double time_ = 0.0;
    model::Hit hovered_{model::Target::None, -1};
    int focused_ = -1;
    int program_ = 0;
    int scale_ = 100;
    model::Target lastClickTarget_ = model::Target::None;
    int lastClickParameter_ = -1;
    std::uint32_t lastClickTime_ = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonolizerUI)
};

UI* createUI() { return new MonolizerUI(); }

END_NAMESPACE_DISTRHO
