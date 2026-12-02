#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace spx91 {

class Spx91LookAndFeel final : public juce::LookAndFeel_V4 {
public:
    static constexpr uint32_t kCyanAccent = 0xff2ab8c6;
    static constexpr uint32_t kPanelDark  = 0xff1b1d21;
    static constexpr uint32_t kPanelMid   = 0xff24272d;
    static constexpr uint32_t kSilkWhite  = 0xffe4e8ec;
    static constexpr uint32_t kSilkDim    = 0xff9aa3ad;

    Spx91LookAndFeel() {
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff14161a));
        setColour(juce::ComboBox::textColourId, juce::Colour(kSilkWhite));
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff3c424a));
        setColour(juce::ComboBox::arrowColourId, juce::Colour(kCyanAccent));

        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff181b20));
        setColour(juce::PopupMenu::textColourId, juce::Colour(kSilkWhite));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff23525b));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(4.0f);
        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        const bool enabled = slider.isEnabled();

        // Authentic Yamaha SPX91 raised-ridge bar-style INPUT knob
        if (slider.getProperties().getWithDefault("isYamahaInputKnob", false)) {
            const float knobR = radius * 0.78f;

            // 11 crisp white radial tick marks around the dial (no colored arc)
            constexpr int kNumTicks = 11;
            for (int i = 0; i < kNumTicks; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kNumTicks - 1);
                const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
                const float r0 = knobR + 2.2f;
                const float r1 = knobR + 6.0f;
                g.setColour(juce::Colour(0xffe4e8ec));
                g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0,
                           cx + std::sin(a) * r1, cy - std::cos(a) * r1, 1.45f);
            }

            // Deep circular recess shadow around knob base
            g.setColour(juce::Colour(0xff060708));
            g.fillEllipse(cx - knobR - 1.2f, cy - knobR - 0.8f, (knobR + 1.2f) * 2.0f, (knobR + 1.2f) * 2.0f);

            // Matte dark charcoal circular knob body
            juce::ColourGradient bodyGrad(
                juce::Colour(0xff34373c), cx - knobR * 0.55f, cy - knobR * 0.55f,
                juce::Colour(0xff1e2024), cx + knobR * 0.55f, cy + knobR * 0.65f, true);
            g.setGradientFill(bodyGrad);
            g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

            // Subtle upper-left specular rim highlight on circular skirt
            juce::Path rimHighlight;
            rimHighlight.addCentredArc(cx, cy, knobR - 0.5f, knobR - 0.5f, 0.0f, -2.5f, 0.8f, true);
            g.setColour(juce::Colour(0x48c8cfd8));
            g.strokePath(rimHighlight, juce::PathStrokeType(1.0f));

            // Full-diameter raised center ridge rotated with the knob angle
            g.saveState();
            g.addTransform(juce::AffineTransform::rotation(angle, cx, cy));

            const float ridgeW = knobR * 0.50f;
            const float ridgeH = knobR * 1.94f;
            const juce::Rectangle<float> ridgeRect(cx - ridgeW * 0.5f, cy - ridgeH * 0.5f, ridgeW, ridgeH);

            // Clip ridge cleanly to circular knob silhouette
            juce::Path knobClip;
            knobClip.addEllipse(cx - knobR + 0.4f, cy - knobR + 0.4f, (knobR - 0.4f) * 2.0f, (knobR - 0.4f) * 2.0f);
            g.reduceClipRegion(knobClip);

            // Raised ridge body
            juce::ColourGradient ridgeGrad(
                juce::Colour(0xff3a3e44), ridgeRect.getX(), cy,
                juce::Colour(0xff23262a), ridgeRect.getRight(), cy, false);
            g.setGradientFill(ridgeGrad);
            g.fillRect(ridgeRect);

            // Crisp left bevel highlight and right shadow edge of the ridge
            g.setColour(juce::Colour(0xff6b7078));
            g.drawLine(ridgeRect.getX() + 0.6f, ridgeRect.getY(), ridgeRect.getX() + 0.6f, ridgeRect.getBottom(), 1.1f);
            g.setColour(juce::Colour(0xff0f1114));
            g.drawLine(ridgeRect.getRight() - 0.4f, ridgeRect.getY(), ridgeRect.getRight() - 0.4f, ridgeRect.getBottom(), 1.2f);
            g.drawLine(ridgeRect.getX() - 0.6f, ridgeRect.getY(), ridgeRect.getX() - 0.6f, ridgeRect.getBottom(), 1.0f);

            // Crisp bright white pointer indicator inset at top end of ridge
            const float notchW = std::max(2.6f, ridgeW * 0.30f);
            const float notchH = knobR * 0.46f;
            const juce::Rectangle<float> notchRect(cx - notchW * 0.5f, cy - knobR + 0.5f, notchW, notchH);
            g.setColour(juce::Colour(0xff101215));
            g.fillRect(notchRect.expanded(0.7f, 0.4f));
            g.setColour(juce::Colour(0xfff2f5f8));
            g.fillRect(notchRect);

            g.restoreState();
            return;
        }

        const bool isCyan = slider.getProperties().getWithDefault("cyanAccent", false);

        constexpr int kNumTicks = 11;
        for (int i = 0; i < kNumTicks; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kNumTicks - 1);
            const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
            const float r0 = radius + 1.0f;
            const float r1 = radius + ((i == 0 || i == 5 || i == 10) ? 4.2f : 2.8f);
            g.setColour(enabled ? juce::Colour(0xff6b727c) : juce::Colour(0xff35383e));
            g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0,
                       cx + std::sin(a) * r1, cy - std::cos(a) * r1, 1.1f);
        }

        if (enabled) {
            juce::Path arc;
            arc.addCentredArc(cx, cy, radius - 0.5f, radius - 0.5f, 0.0f, rotaryStartAngle, angle, true);
            g.setColour(isCyan ? juce::Colour(kCyanAccent) : juce::Colour(0xffd0d6dc));
            g.strokePath(arc, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float knobR = radius * 0.80f;
        g.setColour(juce::Colour(0x88000000));
        g.fillEllipse(cx - knobR + 1.5f, cy - knobR + 2.5f, knobR * 2.0f, knobR * 2.0f);

        juce::ColourGradient bodyGrad(
            juce::Colour(enabled ? 0xff3b3f47 : 0xff282a2f), cx - knobR * 0.5f, cy - knobR * 0.6f,
            juce::Colour(0xff141619), cx + knobR * 0.5f, cy + knobR * 0.7f, true);
        g.setGradientFill(bodyGrad);
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        g.setColour(juce::Colour(enabled ? 0xff5a606a : 0xff32353b));
        g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

        const float innerR = knobR * 0.74f;
        g.setColour(juce::Colour(enabled ? 0xff212429 : 0xff1b1d20));
        g.fillEllipse(cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);

        const float p0 = innerR * 0.25f;
        const float p1 = knobR * 0.90f;
        g.setColour(enabled ? (isCyan ? juce::Colour(kCyanAccent) : juce::Colour(0xfff0f4f8))
                            : juce::Colour(0xff4a4f57));
        g.drawLine(cx + std::sin(angle) * p0, cy - std::cos(angle) * p0,
                   cx + std::sin(angle) * p1, cy - std::cos(angle) * p1, 2.2f);
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override {
        const bool isSquareHw = button.getProperties().getWithDefault("isSquareHw", false);
        const bool toggled    = button.getToggleState();
        const bool isHero     = button.getProperties().getWithDefault("isHero", false);

        if (isSquareHw) {
            const auto outer = button.getLocalBounds().toFloat();

            // Deep recessed bezel pocket around each Yamaha SPX91 square keycap
            g.setColour(juce::Colour(0xff0b0c0e));
            g.fillRoundedRectangle(outer, 2.0f);

            const auto cap = outer.reduced(shouldDrawButtonAsDown ? 2.5f : 1.8f);
            juce::Colour capTop = juce::Colour(0xff353940);
            juce::Colour capBot = juce::Colour(0xff1e2126);
            if (shouldDrawButtonAsDown) {
                capTop = capTop.darker(0.28f);
                capBot = capBot.darker(0.20f);
            } else if (shouldDrawButtonAsHighlighted) {
                capTop = capTop.brighter(0.14f);
                capBot = capBot.brighter(0.10f);
            }

            juce::ColourGradient grad(capTop, cap.getX(), cap.getY(),
                                      capBot, cap.getX(), cap.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(cap, 1.8f);

            // Signature Yamaha crisp top metallic highlight edge + dark bottom lip
            g.setColour(juce::Colour(shouldDrawButtonAsDown ? 0xff40444d : 0xff6e747e));
            g.drawHorizontalLine(static_cast<int>(cap.getY()) + 1, cap.getX() + 1.5f, cap.getRight() - 1.5f);
            g.setColour(juce::Colour(0xff111316));
            g.drawRoundedRectangle(cap, 1.8f, 1.0f);

            // Top-center recessed horizontal red/orange pill LED (like PARAMETER / BALANCE / UTILITY / BYPASS)
            if (button.getProperties().getWithDefault("hasTopLed", false)) {
                const float ledW = std::min(14.0f, cap.getWidth() * 0.34f);
                const float ledH = 3.2f;
                const juce::Rectangle<float> ledRect(cap.getCentreX() - ledW * 0.5f,
                                                     cap.getY() + 4.8f,
                                                     ledW, ledH);
                const bool ledOn = toggled || button.getProperties().getWithDefault("ledFlash", false);
                if (ledOn) {
                    g.setColour(juce::Colour(0x55ff3b22));
                    g.fillRoundedRectangle(ledRect.expanded(2.2f, 1.8f), 2.5f);
                    g.setColour(juce::Colour(0xffec462f));
                    g.fillRoundedRectangle(ledRect, 1.4f);
                } else {
                    g.setColour(juce::Colour(0xff2c2224));
                    g.fillRoundedRectangle(ledRect, 1.4f);
                }
            }
            return;
        }

        // Utility-drawer quick-recall buttons
        const auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        juce::Colour base = isHero
            ? (toggled ? juce::Colour(0xff1e5f68) : juce::Colour(0xff223c42))
            : (toggled ? juce::Colour(0xff254e56) : juce::Colour(0xff2b2f36));

        if (shouldDrawButtonAsDown)
            base = base.darker(0.25f);
        else if (shouldDrawButtonAsHighlighted)
            base = base.brighter(0.12f);

        juce::ColourGradient grad(base.brighter(0.10f), bounds.getX(), bounds.getY(),
                                  base.darker(0.16f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 2.5f);

        g.setColour(juce::Colour((isHero && toggled) ? kCyanAccent : 0xff4b515c));
        g.drawRoundedRectangle(bounds, 2.5f, (isHero && toggled) ? 1.4f : 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool shouldDrawButtonAsDown) override {
        const bool isSquareHw = button.getProperties().getWithDefault("isSquareHw", false);
        const int arrowDir    = static_cast<int>(button.getProperties().getWithDefault("arrowDir", 0));

        if (isSquareHw && arrowDir != 0) {
            // Exact Yamaha SPX91 hollow white outline stepped arrow glyph (UP = +1, DOWN = -1)
            auto area = button.getLocalBounds().toFloat().reduced(10.0f, 9.0f);
            if (shouldDrawButtonAsDown)
                area = area.translated(0.0f, 0.8f);

            const float cx = area.getCentreX();
            const float xL = area.getX();
            const float xR = area.getRight();
            const float yT = area.getY();
            const float yB = area.getBottom();
            const float notchX = area.getWidth() * 0.24f;
            const float notchY = area.getHeight() * 0.16f;

            juce::Path p;
            if (arrowDir > 0) {
                // Upward hollow Yamaha SPX91 arrow with recessed center base notch
                p.startNewSubPath(cx, yT);
                p.lineTo(xR, yB - notchY);
                p.lineTo(cx + notchX, yB - notchY);
                p.lineTo(cx + notchX, yB);
                p.lineTo(cx - notchX, yB);
                p.lineTo(cx - notchX, yB - notchY);
                p.lineTo(xL, yB - notchY);
                p.closeSubPath();
            } else {
                // Downward hollow Yamaha SPX91 arrow with recessed center top notch
                p.startNewSubPath(cx, yB);
                p.lineTo(xR, yT + notchY);
                p.lineTo(cx + notchX, yT + notchY);
                p.lineTo(cx + notchX, yT);
                p.lineTo(cx - notchX, yT);
                p.lineTo(cx - notchX, yT + notchY);
                p.lineTo(xL, yT + notchY);
                p.closeSubPath();
            }

            g.setColour(juce::Colour(0xffe6eaee));
            g.strokePath(p, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
            return;
        }

        if (isSquareHw) {
            auto area = button.getLocalBounds().reduced(3, 3);
            if (button.getProperties().getWithDefault("hasTopLed", false))
                area.removeFromTop(7);
            if (shouldDrawButtonAsDown)
                area = area.translated(0, 1);

            g.setFont(juce::Font(juce::FontOptions(8.6f, juce::Font::bold)));
            g.setColour(button.isEnabled() ? juce::Colour(0xffe6eaee) : juce::Colour(0xff666c75));
            g.drawFittedText(button.getButtonText(), area, juce::Justification::centred, 2, 0.85f);
            return;
        }

        // Standard utility-drawer buttons
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.setColour(button.isEnabled() ? juce::Colour(kSilkWhite) : juce::Colour(0xff666c75));
        g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(4, 1), juce::Justification::centred, 1);
    }
};

} // namespace spx91
