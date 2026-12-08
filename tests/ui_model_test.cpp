// Editor geometry and value text.

#include <cstring>

#include "DistrhoPluginInfo.h"
#include "MonolizerUIModel.hpp"
#include "check.h"

using namespace monolizer::ui;

namespace {

bool inside(const Rect& inner, const Rect& outer) {
    return inner.x >= outer.x - 0.01f && inner.y >= outer.y - 0.01f &&
           inner.right() <= outer.right() + 0.01f &&
           inner.bottom() <= outer.bottom() + 0.01f;
}

bool overlap(const Rect& a, const Rect& b) {
    return a.x < b.right() - 0.01f && b.x < a.right() - 0.01f &&
           a.y < b.bottom() - 0.01f && b.y < a.bottom() - 0.01f;
}

bool text(const std::uint32_t index, const float value, const char* expected) {
    char buffer[40]{};
    formatValue(index, value, buffer, sizeof(buffer));
    return std::strcmp(buffer, expected) == 0;
}

} // namespace

int main() {
    const Rect window{0.0f, 0.0f, kWidth, kHeight};
    CHECK(kWidth == static_cast<float>(DISTRHO_UI_DEFAULT_WIDTH));
    CHECK(kHeight == static_cast<float>(DISTRHO_UI_DEFAULT_HEIGHT));
    CHECK(inside(visualizerRect(), window));
    CHECK(inside(controlsRect(), window));
    CHECK(!overlap(visualizerRect(), controlsRect()));
    CHECK(inside(optionsRect(), window));
    CHECK(!overlap(controlsRect(), optionsRect()));
    // From top to bottom: name, visualizer, knobs, options, footer.
    CHECK(kLogoY + 16.0f < visualizerRect().y);
    CHECK(controlsRect().bottom() < optionsRect().y);
    CHECK(optionsRect().bottom() < kFooterY - 6.0f);
    CHECK(kFooterY + 8.0f < kHeight - 20.0f);

    // The editor has knobs for Frequency, Knee and Mono, in that order.
    CHECK(kKnobParameters[0] == kParameterFrequency);
    CHECK(kKnobParameters[1] == kParameterKnee);
    CHECK(kKnobParameters[2] == kParameterMono);
    CHECK(knobSlot(kParameterFrequency) == 0);
    CHECK(knobSlot(kParameterMono) == 2);
    CHECK(knobSlot(kParameterMonitor) == -1);
    CHECK(knobSlot(kParameterGain) == -1);

    for (std::size_t slot = 0; slot < kKnobCount; ++slot) {
        const Rect area = knobRect(slot);
        const float cx = knobCentreX(slot);
        CHECK(inside(area, window));
        for (std::size_t other = slot + 1; other < kKnobCount; ++other)
            CHECK(!overlap(area, knobRect(other)));
        // The knob, its caption and its value are inside the area.
        const Rect knob{cx - kKnobRadius, knobCentreY() - kKnobRadius,
                        2.0f * kKnobRadius, 2.0f * kKnobRadius};
        CHECK(inside(knob, area));
        CHECK(inside(knob, controlsRect()));
        CHECK(captionY() > knob.bottom() + 8.0f);
        CHECK(valueY() > captionY() + 14.0f);
        CHECK(valueY() + 8.0f < area.bottom());
        // A hit test on the knob and on its value finds the parameter.
        const int parameter = static_cast<int>(kKnobParameters[slot]);
        CHECK(parameterAt(cx, knobCentreY()) == parameter);
        CHECK(parameterAt(cx, valueY()) == parameter);
    }
    // The knobs are spaced evenly about the centre of the window.
    CHECK_NEAR(knobCentreX(1), kWidth * 0.5f, 0.01);
    CHECK_NEAR(knobCentreX(1) - knobCentreX(0), knobCentreX(2) - knobCentreX(1),
               0.01);
    // The header: three buttons beside the product name, above the
    // visualizer.
    {
        const Rect header[] = {bypassRect(), programRect(), scaleRect()};
        // The name is about 170 units wide.
        const Rect name{kWidth * 0.5f - 90.0f, kLogoY - 18.0f, 180.0f, 36.0f};
        for (std::size_t i = 0; i < 3; ++i) {
            CHECK(inside(header[i], window));
            CHECK(header[i].bottom() < visualizerRect().y);
            CHECK(!overlap(header[i], name));
            for (std::size_t j = i + 1; j < 3; ++j)
                CHECK(!overlap(header[i], header[j]));
        }
        CHECK(hitTest(bypassRect().centreX(), bypassRect().centreY()).target ==
              Target::Bypass);
        CHECK(hitTest(programRect().centreX(), programRect().centreY()).target ==
              Target::Program);
        CHECK(hitTest(scaleRect().centreX(), scaleRect().centreY()).target ==
              Target::Scale);
    }

    // The options row: a small knob at each end and four buttons between.
    CHECK(kMiniParameters[0] == kParameterLowGain);
    CHECK(kMiniParameters[1] == kParameterHighWidth);
    CHECK(kPillParameters[0] == kParameterAutoFrequency);
    CHECK(kPillParameters[1] == kParameterSource);
    CHECK(kPillParameters[2] == kParameterPhase);
    CHECK(kPillParameters[3] == kParameterMonitor);
    for (std::size_t slot = 0; slot < kMiniCount; ++slot) {
        const Rect area = miniRect(slot);
        CHECK(inside(area, window));
        const Rect knob{miniCentreX(slot) - kMiniRadius,
                        miniCentreY() - kMiniRadius, 2.0f * kMiniRadius,
                        2.0f * kMiniRadius};
        CHECK(inside(knob, area));
        CHECK(inside(knob, optionsRect()));
        CHECK(optionCaptionY() > knob.bottom() + 6.0f);
        const int parameter = static_cast<int>(kMiniParameters[slot]);
        CHECK(miniSlot(kMiniParameters[slot]) == static_cast<int>(slot));
        const Hit onKnob = hitTest(miniCentreX(slot), miniCentreY());
        CHECK(onKnob.target == Target::Knob && onKnob.parameter == parameter);
        const Hit onValue = hitTest(miniCentreX(slot), optionValueY());
        CHECK(onValue.target == Target::Value && onValue.parameter == parameter);
        CHECK(inside(valueRect(kMiniParameters[slot]), area));
        for (std::size_t pill = 0; pill < kPillCount; ++pill)
            CHECK(!overlap(area, pillRect(pill)));
    }
    for (std::size_t slot = 0; slot < kPillCount; ++slot) {
        const Rect pill = pillRect(slot);
        CHECK(inside(pill, optionsRect()));
        CHECK(optionCaptionY() > pill.bottom() + 6.0f);
        for (std::size_t other = slot + 1; other < kPillCount; ++other)
            CHECK(!overlap(pill, pillRect(other)));
        const Hit hit = hitTest(pill.centreX(), pill.centreY());
        CHECK(hit.target == Target::Pill &&
              hit.parameter == static_cast<int>(kPillParameters[slot]));
        CHECK(pillSlot(kPillParameters[slot]) == static_cast<int>(slot));
    }
    // The buttons are centred in the window.
    CHECK_NEAR(pillRect(0).x + pillRect(kPillCount - 1).right(), kWidth, 0.01);

    // Hit tests for the large knobs and the visualizer.
    for (std::size_t slot = 0; slot < kKnobCount; ++slot) {
        const int parameter = static_cast<int>(kKnobParameters[slot]);
        const Hit onKnob = hitTest(knobCentreX(slot), knobCentreY());
        CHECK(onKnob.target == Target::Knob && onKnob.parameter == parameter);
        const Hit onCaption = hitTest(knobCentreX(slot), captionY());
        CHECK(onCaption.target == Target::Knob);
        const Hit onValue = hitTest(knobCentreX(slot), valueY());
        CHECK(onValue.target == Target::Value && onValue.parameter == parameter);
        CHECK(inside(valueRect(kKnobParameters[slot]), knobRect(slot)));
    }
    CHECK(hitTest(visualizerRect().centreX(), visualizerRect().centreY())
              .target == Target::Visualizer);
    CHECK(hitTest(5.0, 5.0).target == Target::None);
    CHECK(valueRect(kParameterMonitor).width == 0.0f);

    // A click on a button selects the next value.
    CHECK(nextChoice(kParameterSource, 0.0f) == 1.0f);
    CHECK(nextChoice(kParameterSource, 1.0f) == 2.0f);
    CHECK(nextChoice(kParameterSource, 2.0f) == 0.0f);
    CHECK(nextChoice(kParameterAutoFrequency, 0.0f) == 1.0f);
    CHECK(nextChoice(kParameterAutoFrequency, 1.0f) == 0.0f);
    CHECK(nextChoice(kParameterBypass, 1.0f) == 0.0f);

    // The editor sizes.
    CHECK(nextScale(100) == 150 && nextScale(150) == 200 &&
          nextScale(200) == 100);
    CHECK(validScale(0) == 100 && validScale(160) == 150 &&
          validScale(900) == 200);

    // A drag in the visualizer: upward gives more Mono.
    CHECK_NEAR(dragMono(50.0f, -75.0), 100.0, 1e-4);
    CHECK_NEAR(dragMono(50.0f, 30.0), 30.0, 1e-4);
    CHECK(dragMono(50.0f, 1000.0) == 0.0f);

    // Typed values.
    {
        float value = 0.0f;
        CHECK(parseValue(kParameterFrequency, "250", value) && value == 250.0f);
        CHECK(parseValue(kParameterFrequency, "0.3k", value));
        CHECK_NEAR(value, 300.0, 1e-3);
        CHECK(parseValue(kParameterFrequency, "1 kHz", value) && value == 1000.0f);
        CHECK(parseValue(kParameterFrequency, "99999", value) && value == 1000.0f);
        CHECK(parseValue(kParameterKnee, "0,25", value));
        CHECK_NEAR(value, 0.25, 1e-6);
        CHECK(parseValue(kParameterMono, "40%", value) && value == 40.0f);
        CHECK(parseValue(kParameterLowGain, "-3.5 dB", value));
        CHECK_NEAR(value, -3.5, 1e-6);
        CHECK(parseValue(kParameterLowGain, "+2", value) && value == 2.0f);
        value = 7.0f;
        CHECK(!parseValue(kParameterMono, "", value));
        CHECK(!parseValue(kParameterMono, "abc", value));
        CHECK(!parseValue(kParameterMono, "-", value));
        CHECK(!parseValue(99, "1", value));
        CHECK(value == 7.0f);
        CHECK(entryCharacter('5') && entryCharacter('.') && entryCharacter('-'));
        CHECK(!entryCharacter('a') && !entryCharacter(' '));
    }

    CHECK(parameterAt(5.0, 5.0) == -1);
    CHECK(parameterAt(visualizerRect().centreX(), visualizerRect().centreY()) ==
          -1);

    CHECK(text(kParameterFrequency, 120.0f, "120 Hz"));
    CHECK(text(kParameterFrequency, 1000.0f, "1000 Hz"));
    CHECK(text(kParameterKnee, 0.5f, "0.50"));
    CHECK(text(kParameterKnee, 1.0f, "1.00"));
    CHECK(text(kParameterMono, 100.0f, "100%"));
    CHECK(text(kParameterMonitor, 1.0f, "Removed"));
    CHECK(text(kParameterGain, 0.0f, "0.0 dB"));
    CHECK(text(kParameterGain, -0.01f, "0.0 dB"));
    CHECK(text(kParameterGain, -3.0f, "-3.0 dB"));
    CHECK(text(kParameterGain, 4.5f, "+4.5 dB"));
    CHECK(text(kParameterLowGain, -6.0f, "-6.0 dB"));
    CHECK(text(kParameterHighWidth, 150.0f, "150%"));
    CHECK(text(kParameterSource, 1.0f, "Left"));
    CHECK(text(kParameterPhase, 1.0f, "Linear"));
    CHECK(text(kParameterAutoFrequency, 1.0f, "On"));
    CHECK(text(kParameterBypass, 0.0f, "Off"));
    {
        char buffer[64]{};
        formatLatency(4608, 48000.0, buffer, sizeof(buffer));
        CHECK(std::strcmp(buffer, "Linear phase - latency 96 ms") == 0);
    }

    return test::result("ui-model");
}
