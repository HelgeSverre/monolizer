#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#ifdef MONOLIZER_UI_CAPTURE
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <OpenGL/gl.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#include <GL/gl.h>
#include <GL/glext.h>
#endif
#endif

#include "DistrhoUI.hpp"
#ifdef MONOLIZER_UI_CAPTURE
#include "Application.hpp"
#endif
#include "MonolizerUIResources.hpp"
#include "UIInteraction.hpp"

namespace monolizer::ui::shared {

using Color = DGL_NAMESPACE::Color;

inline constexpr float kPi = 3.14159265358979323846f;
// A knob turns through 270 degrees. The gap is at the bottom.
inline constexpr float kArcStart = 0.75f * kPi;
inline constexpr float kArcRange = 1.5f * kPi;

inline Color alpha(const Color& color, const float value) noexcept {
    Color result = color;
    result.alpha = value;
    return result;
}

// The look of the editor: one light grey surface. A raised part has a dark
// shadow at the lower right and a white one at the upper left. The
// visualizer is a dark window in that surface. Cyan is the only accent: the
// pointer of a knob and the lines in the visualizer.
inline const Color kSurface(224, 224, 224);     // window and knobs
inline const Color kShadowDark(190, 190, 190);  // lower right of a raised part
inline const Color kShadowLight(255, 255, 255); // upper left of a raised part
inline const Color kLogo(42, 42, 42);           // product name
inline const Color kInk(51, 51, 51);            // captions
inline const Color kValue(85, 85, 85);          // values
inline const Color kFooter(119, 119, 119);      // footer text
inline const Color kAccent(95, 242, 255);       // knob pointer, visualizer lines
inline const Color kGlass(5, 6, 8);             // visualizer background

struct KnobStyle {
    bool active = false;      // the pointer drags this knob
    bool highlighted = false; // hover
    bool focused = false;     // keyboard focus
    bool dimmed = false;      // the control does not set the value now
    // The position of the default value, 0 to 1. A negative number draws
    // no range marks.
    float defaultValue = -1.0f;
};

class Canvas : public DISTRHO_NAMESPACE::UI {
protected:
    Canvas(const uint width, const uint height, const float logicalWidth,
           const float logicalHeight)
        : UI(width, height), logicalWidth_(logicalWidth),
          logicalHeight_(logicalHeight) {
        loadSharedResources();
        // Text uses Inter, Regular and Bold, which has the SIL Open Font
        // License (assets/ui/ui-font-OFL.txt).
        createFontFromMemory("regular", MonolizerUIResources::ui_regularData,
                             MonolizerUIResources::ui_regularDataSize, false);
        createFontFromMemory("bold", MonolizerUIResources::ui_boldData,
                             MonolizerUIResources::ui_boldDataSize, false);
    }

    void beginLogicalFrame() {
        // NanoVG fills a path that has several parts with the stencil
        // buffer and expects it to be zero. After the window moves to a
        // display with another scale, the buffer is new and holds other
        // values. The first frame then fills the whole bounding box of such
        // a path. Clear the buffer for each frame.
        glStencilMask(0xffffffffu);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT);
        save();
        scale(static_cast<float>(getWidth()) / logicalWidth_,
              static_cast<float>(getHeight()) / logicalHeight_);
        fontFace("regular");
    }

    void endLogicalFrame() { restore(); }

    double logicalX(const double x) const noexcept {
        return logicalCoordinate(x, logicalWidth_,
                                 static_cast<double>(getWidth()));
    }

    double logicalY(const double y) const noexcept {
        return logicalCoordinate(y, logicalHeight_,
                                 static_cast<double>(getHeight()));
    }

    // True only in the screenshot build while it writes images. Pointer
    // motion and animation must not change a scripted image.
    bool capturing() const noexcept {
#ifdef MONOLIZER_UI_CAPTURE
        return captureDirectory_ != nullptr;
#else
        return false;
#endif
    }

    void roundedPath(const Rect& r, const float radius) {
        beginPath();
        roundedRect(r.x, r.y, r.width, r.height, radius);
    }

    // One line of text in the regular face.
    void label(const float x, const float y, const char* const string,
               const float size, const Color& color,
               const int align = ALIGN_CENTER | ALIGN_MIDDLE) {
        fontSize(size);
        textAlign(align);
        fillColor(color);
        text(x, y, string, nullptr);
    }

    // One line of text in the bold face.
    void boldLabel(const float x, const float y, const char* const string,
                   const float size, const Color& color,
                   const int align = ALIGN_CENTER | ALIGN_MIDDLE) {
        fontFace("bold");
        label(x, y, string, size, color, align);
        fontFace("regular");
    }

    // The window background: the flat surface.
    void drawSurface() {
        beginPath();
        rect(0.0f, 0.0f, logicalWidth_, logicalHeight_);
        fillColor(kSurface);
        fill();
    }

    // The two shadows of a raised part with the outline `r` and the corner
    // radius `radius`: dark at the lower right, white at the upper left.
    void drawRaisedShadows(const Rect& r, const float radius,
                           const float offset, const float blur) {
        const float reach = offset + blur;
        for (const bool light : {false, true}) {
            const float shift = light ? -offset : offset;
            const Color& color = light ? kShadowLight : kShadowDark;
            beginPath();
            rect(r.x - reach, r.y - reach, r.width + 2.0f * reach,
                 r.height + 2.0f * reach);
            fillPaint(boxGradient(r.x + shift, r.y + shift, r.width, r.height,
                                  radius, blur, color, alpha(color, 0.0f)));
            fill();
        }
    }

    // The dark window of the visualizer, set into the surface: the rim is
    // dark at the upper left and white at the lower right.
    void drawWindow(const Rect& r, const float radius) {
        const float rim = 1.5f;
        roundedPath({r.x - rim, r.y - rim, r.width + 2.0f * rim,
                     r.height + 2.0f * rim},
                    radius + rim);
        fillPaint(linearGradient(r.x, r.y, r.right(), r.bottom(), kShadowDark,
                                 kShadowLight));
        fill();
        roundedPath(r, radius);
        fillColor(kGlass);
        fill();
        // A faint light in the middle, so the window is not a flat black.
        roundedPath(r, radius);
        fillPaint(radialGradient(r.centreX(), r.centreY(), 0.0f,
                                 r.width * 0.55f, alpha(kAccent, 0.07f),
                                 alpha(kAccent, 0.0f)));
        fill();
    }

    // A knob: a raised disc in the colour of the surface, with a cyan dot
    // that shows the position.
    void drawKnob(const float cx, const float cy, const float radius,
                  const float value, const KnobStyle& style = {}) {
        const Rect outline{cx - radius, cy - radius, 2.0f * radius,
                           2.0f * radius};
        drawRaisedShadows(outline, radius, radius * 0.2f, radius * 0.5f);
        beginPath();
        circle(cx, cy, radius);
        fillColor(style.highlighted || style.active ? Color(230, 230, 230)
                                                    : kSurface);
        fill();
        if (style.focused) {
            beginPath();
            circle(cx, cy, radius - 1.0f);
            strokeWidth(1.5f);
            strokeColor(alpha(kAccent, 0.9f));
            stroke();
        }

        // Range marks outside the knob: a line at each end of the travel
        // and a dot at the default value.
        if (style.defaultValue >= 0.0f) {
            const float inner = radius + std::max(4.0f, radius * 0.10f);
            const float outer = inner + std::max(4.0f, radius * 0.10f);
            beginPath();
            for (const float end : {0.0f, 1.0f}) {
                const float a = kArcStart + kArcRange * end;
                moveTo(cx + std::cos(a) * inner, cy + std::sin(a) * inner);
                lineTo(cx + std::cos(a) * outer, cy + std::sin(a) * outer);
            }
            strokeWidth(1.5f);
            strokeColor(Color(150, 150, 150));
            stroke();
            const float a = kArcStart +
                            kArcRange * std::clamp(style.defaultValue, 0.0f, 1.0f);
            const float middle = (inner + outer) * 0.5f;
            beginPath();
            circle(cx + std::cos(a) * middle, cy + std::sin(a) * middle, 1.7f);
            fillColor(Color(150, 150, 150));
            fill();
        }

        const float angle =
            kArcStart + kArcRange * std::clamp(value, 0.0f, 1.0f);
        const float dx = cx + std::cos(angle) * radius * 0.64f;
        const float dy = cy + std::sin(angle) * radius * 0.64f;
        const float dot = std::max(2.6f, radius * 0.1f);
        if (style.active) {
            beginPath();
            circle(dx, dy, dot * 2.6f);
            fillPaint(radialGradient(dx, dy, dot, dot * 2.6f,
                                     alpha(kAccent, 0.55f),
                                     alpha(kAccent, 0.0f)));
            fill();
        }
        beginPath();
        circle(dx, dy, dot);
        fillColor(style.dimmed ? Color(176, 176, 176) : kAccent);
        fill();
        // A thin edge keeps the dot visible on the light surface.
        beginPath();
        circle(dx, dy, dot);
        strokeWidth(1.0f);
        strokeColor(Color(0, 0, 0, 0.16f));
        stroke();
    }

    // A button with rounded ends. Off: raised, like a knob. On: pressed
    // into the surface, with a cyan dot before the text.
    void drawPill(const Rect& r, const char* const string, const bool on,
                  const bool highlighted, const float textSize = 12.5f) {
        const float radius = r.height * 0.5f;
        if (on) {
            roundedPath(r, radius);
            fillColor(Color(214, 214, 214));
            fill();
            // The shadow inside the upper left edge.
            roundedPath(r, radius);
            fillPaint(boxGradient(r.x + 2.5f, r.y + 2.5f, r.width, r.height,
                                  radius, 6.0f, alpha(kShadowDark, 0.0f),
                                  alpha(Color(150, 150, 150), 0.75f)));
            fill();
        } else {
            drawRaisedShadows(r, radius, 3.0f, 7.0f);
            roundedPath(r, radius);
            fillColor(highlighted ? Color(231, 231, 231) : kSurface);
            fill();
        }
        fontFace("bold");
        fontSize(textSize);
        const float width = textWidth(string);
        const float dot = on ? 9.0f : 0.0f;
        const float left = r.centreX() - (width + dot) * 0.5f;
        if (on) {
            beginPath();
            circle(left + 2.5f, r.centreY(), 2.8f);
            fillColor(kAccent);
            fill();
            beginPath();
            circle(left + 2.5f, r.centreY(), 2.8f);
            strokeWidth(1.0f);
            strokeColor(Color(0, 0, 0, 0.18f));
            stroke();
        }
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(on ? kLogo : kValue);
        text(left + dot, r.centreY() + 0.5f, string, nullptr);
        fontFace("regular");
    }

    float textWidth(const char* const string) {
        DGL_NAMESPACE::Rectangle<float> bounds;
        return textBounds(0.0f, 0.0f, string, nullptr, bounds);
    }

    // The field for a typed value: the text and a cursor after it.
    void drawEntry(const Rect& r, const char* const string,
                   const float textSize) {
        roundedPath(r, 4.0f);
        fillColor(Color(246, 246, 246));
        fill();
        roundedPath(r, 4.0f);
        strokeWidth(1.0f);
        strokeColor(Color(150, 150, 150));
        stroke();
        fontSize(textSize);
        const float width = textWidth(string);
        label(r.centreX(), r.centreY() + 0.5f, string, textSize, kLogo);
        beginPath();
        rect(r.centreX() + width * 0.5f + 1.5f, r.y + 4.0f, 1.2f,
             r.height - 8.0f);
        fillColor(kLogo);
        fill();
    }

    // Called from the host's UI timer. A subclass uses it for work that it
    // delayed.
    virtual void onIdle() {}

    void uiIdle() override {
        onIdle();
#ifdef MONOLIZER_UI_CAPTURE
        captureIdle();
#endif
    }

#ifdef MONOLIZER_UI_CAPTURE
    // Capture build only (`just screenshots`). The UI applies each state that
    // the subclass defines, draws it, and writes the framebuffer to
    // $MONOLIZER_UI_CAPTURE_DIR/<state name>.bmp. It quits after the last one.
    virtual std::size_t captureStateCount() const { return 1; }
    virtual const char* captureStateName(std::size_t) const { return "ui"; }
    virtual void applyCaptureState(std::size_t) {}

    // Display test (`tools/display_test.sh`): MONOLIZER_UI_MOVE holds window
    // positions as "x,y;x,y". The editor moves its window to each position
    // in turn, with a pause between the moves, and prints its size and scale factor.
    void moveIdle() {
        if (movePositions_ == nullptr || ++moveTicks_ % 150 != 0)
            return;
        int x = 0;
        int y = 0;
        int used = 0;
        if (std::sscanf(movePositions_, "%d,%d%n", &x, &y, &used) != 2) {
            movePositions_ = nullptr;
            return;
        }
        movePositions_ += used;
        if (*movePositions_ == ';')
            ++movePositions_;
        getWindow().setOffset(x, y);
        std::printf("move %d,%d\n", x, y);
        std::fflush(stdout);
        moveReport_ = 75;
    }

    void captureIdle() {
        moveIdle();
        if (moveReport_ > 0 && --moveReport_ == 0) {
            std::printf("size %ux%u scale %.2f\n", getWidth(), getHeight(),
                        getScaleFactor());
            std::fflush(stdout);
        }
        if (captureDirectory_ == nullptr)
            return;
        // Let the host window reach its final size before the first frame.
        if (++captureIdleTicks_ < 30)
            return;
        if (captureState_ >= captureStateCount()) {
            getApp().quit();
            return;
        }
        if (!captureApplied_) {
            applyCaptureState(captureState_);
            captureApplied_ = true;
            captureWritten_ = false;
            captureFrames_ = 0;
        } else if (captureWritten_) {
            ++captureState_;
            captureApplied_ = false;
            return;
        }
        repaint();
    }

private:
    void onDisplay() override {
        NanoVG::beginFrame(getWidth(), getHeight());
        onNanoDisplay();
        NanoVG::endFrame();
        if (captureApplied_ && !captureWritten_ && ++captureFrames_ >= 2)
            writeCapture();
    }

    // Draw the editor into an offscreen buffer and write that buffer. The
    // window itself can be smaller than the editor at the capture scale,
    // when the screen is too small for it. The offscreen buffer always has
    // the full size.
    void writeCapture() {
        const int width = static_cast<int>(getWidth());
        const int height = static_cast<int>(getHeight());
        const std::size_t rowBytes =
            (static_cast<std::size_t>(width) * 3U + 3U) & ~std::size_t{3};
        std::vector<unsigned char> pixels(rowBytes *
                                          static_cast<std::size_t>(height));

        GLint previousBuffer = 0;
        GLint viewport[4]{};
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousBuffer);
        glGetIntegerv(GL_VIEWPORT, viewport);
        GLuint buffer = 0;
        GLuint colour = 0;
        GLuint stencil = 0;
        glGenFramebuffers(1, &buffer);
        glBindFramebuffer(GL_FRAMEBUFFER, buffer);
        glGenTextures(1, &colour);
        glBindTexture(GL_TEXTURE_2D, colour);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, colour, 0);
        // NanoVG fills paths with the stencil buffer.
        glGenRenderbuffers(1, &stencil);
        glBindRenderbuffer(GL_RENDERBUFFER, stencil);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width,
                              height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                  GL_RENDERBUFFER, stencil);

        const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) ==
                              GL_FRAMEBUFFER_COMPLETE;
        if (complete) {
            glViewport(0, 0, width, height);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT |
                    GL_STENCIL_BUFFER_BIT);
            NanoVG::beginFrame(getWidth(), getHeight());
            onNanoDisplay();
            NanoVG::endFrame();
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            // BMP stores BGR rows from the bottom up with 4-byte row
            // alignment. OpenGL returns the same layout, so the pixels need
            // no conversion.
            glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE,
                         pixels.data());
        } else {
            std::fprintf(stderr, "capture: the offscreen buffer is not complete\n");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousBuffer));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glDeleteRenderbuffers(1, &stencil);
        glDeleteTextures(1, &colour);
        glDeleteFramebuffers(1, &buffer);
        captureWritten_ = true;
        if (!complete)
            return;

        const std::string path = std::string(captureDirectory_) + "/" +
                                 captureStateName(captureState_) + ".bmp";
        if (std::FILE* const file = std::fopen(path.c_str(), "wb")) {
            const auto size = static_cast<unsigned>(54U + pixels.size());
            const auto word = [](unsigned char* out, const unsigned value) {
                out[0] = static_cast<unsigned char>(value);
                out[1] = static_cast<unsigned char>(value >> 8);
                out[2] = static_cast<unsigned char>(value >> 16);
                out[3] = static_cast<unsigned char>(value >> 24);
            };
            unsigned char header[54] = {'B', 'M'};
            word(header + 2, size);
            word(header + 10, 54);
            word(header + 14, 40);
            word(header + 18, static_cast<unsigned>(width));
            word(header + 22, static_cast<unsigned>(height));
            header[26] = 1;
            header[28] = 24;
            word(header + 34, static_cast<unsigned>(pixels.size()));
            std::fwrite(header, 1, sizeof(header), file);
            std::fwrite(pixels.data(), 1, pixels.size(), file);
            std::fclose(file);
            std::printf("%s\n", path.c_str());
        }
    }

    const char* captureDirectory_ = std::getenv("MONOLIZER_UI_CAPTURE_DIR");
    const char* movePositions_ = std::getenv("MONOLIZER_UI_MOVE");
    int moveTicks_ = 0;
    int moveReport_ = 0;
    std::size_t captureState_ = 0;
    int captureIdleTicks_ = 0;
    int captureFrames_ = 0;
    bool captureApplied_ = false;
    bool captureWritten_ = false;
#endif

private:
    float logicalWidth_;
    float logicalHeight_;
};

} // namespace monolizer::ui::shared
