#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <cstdint>

namespace spx91 {

//==============================================================================
// Authentic 2-Digit Slightly Slanted Crimson 7-Segment LED Display ("15")
//==============================================================================
class TwoDigitSevenSeg final : public juce::Component {
public:
    void setNumber(int num, bool isUserRam = false) {
        if (number_ != num || isUserRam_ != isUserRam) {
            number_ = num;
            isUserRam_ = isUserRam;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();

        // Dark charcoal LED housing module inside the black display panel
        g.setColour(juce::Colour(0xff161719));
        g.fillRoundedRectangle(bounds, 2.0f);
        g.setColour(juce::Colour(0xff232528));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 2.0f, 0.9f);

        const auto inner = bounds.reduced(7.0f, 8.0f);
        const float digitW = (inner.getWidth() - 7.0f) * 0.5f;
        const float digitH = inner.getHeight();

        const int clamped = std::clamp(number_, 0, 99);
        const int tens = clamped / 10;
        const int ones = clamped % 10;

        // Slight italic forward slant (~8 degrees, matching real SPX91 LED module)
        g.saveState();
        const float cx = inner.getCentreX();
        const float cy = inner.getCentreY();
        auto slant = juce::AffineTransform::translation(-cx, -cy)
                         .sheared(-0.145f, 0.0f)
                         .translated(cx + 1.5f, cy);
        g.addTransform(slant);

        drawDigit(g, juce::Rectangle<float>(inner.getX(), inner.getY(), digitW, digitH), tens);
        drawDigit(g, juce::Rectangle<float>(inner.getX() + digitW + 7.0f, inner.getY(), digitW, digitH), ones);
        g.restoreState();

        // Subtle decimal dot bottom-right when in User RAM bank (31..36)
        const float dotR = 2.0f;
        const float dotX = bounds.getRight() - 5.5f;
        const float dotY = bounds.getBottom() - 6.0f;
        if (isUserRam_) {
            g.setColour(juce::Colour(0x55ff2424));
            g.fillEllipse(dotX - dotR * 2.1f, dotY - dotR * 2.1f, dotR * 4.2f, dotR * 4.2f);
            g.setColour(juce::Colour(0xffdf2b2b));
            g.fillEllipse(dotX - dotR, dotY - dotR, dotR * 2.0f, dotR * 2.0f);
        }
    }

private:
    static uint8_t segmentMask(int d) noexcept {
        static constexpr std::array<uint8_t, 10> kMask = {
            0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
        };
        return (d >= 0 && d <= 9) ? kMask[static_cast<size_t>(d)] : 0x00;
    }

    static void drawDigit(juce::Graphics& g, juce::Rectangle<float> r, int d) {
        const uint8_t mask = segmentMask(d);
        const float t = std::max(2.6f, r.getWidth() * 0.155f);
        const float gap = t * 0.36f;
        const float x0 = r.getX();
        const float x1 = r.getRight();
        const float y0 = r.getY();
        const float ym = r.getCentreY();
        const float y1 = r.getBottom();

        auto drawH = [&](float y, bool lit) {
            juce::Path p;
            const float lx = x0 + gap;
            const float rx = x1 - gap;
            const float ht = t * 0.5f;
            p.startNewSubPath(lx, y);
            p.lineTo(lx + ht, y - ht);
            p.lineTo(rx - ht, y - ht);
            p.lineTo(rx, y);
            p.lineTo(rx - ht, y + ht);
            p.lineTo(lx + ht, y + ht);
            p.closeSubPath();
            fillSeg(g, p, lit);
        };

        auto drawV = [&](float x, float topY, float botY, bool lit) {
            juce::Path p;
            const float ty = topY + gap;
            const float by = botY - gap;
            const float ht = t * 0.5f;
            p.startNewSubPath(x, ty);
            p.lineTo(x + ht, ty + ht);
            p.lineTo(x + ht, by - ht);
            p.lineTo(x, by);
            p.lineTo(x - ht, by - ht);
            p.lineTo(x - ht, ty + ht);
            p.closeSubPath();
            fillSeg(g, p, lit);
        };

        drawH(y0 + t * 0.5f, (mask & 0x01) != 0);
        drawV(x1 - t * 0.5f, y0 + t * 0.5f, ym, (mask & 0x02) != 0);
        drawV(x1 - t * 0.5f, ym, y1 - t * 0.5f, (mask & 0x04) != 0);
        drawH(y1 - t * 0.5f, (mask & 0x08) != 0);
        drawV(x0 + t * 0.5f, ym, y1 - t * 0.5f, (mask & 0x10) != 0);
        drawV(x0 + t * 0.5f, y0 + t * 0.5f, ym, (mask & 0x20) != 0);
        drawH(ym, (mask & 0x40) != 0);
    }

    static void fillSeg(juce::Graphics& g, const juce::Path& p, bool lit) {
        if (lit) {
            g.setColour(juce::Colour(0x45ff2018));
            g.strokePath(p, juce::PathStrokeType(2.4f));
            g.setColour(juce::Colour(0xffdd281e));
            g.fillPath(p);
        } else {
            g.setColour(juce::Colour(0xff26272a));
            g.fillPath(p);
        }
    }

    int  number_    = 15;
    bool isUserRam_ = false;
};

//==============================================================================
// Authentic 16x2 5x7 Dot-Matrix LCD Screen (Dark Olive Glass + Glowing Green Dots)
//==============================================================================
class Spx91LcdDisplay final : public juce::Component {
public:
    void setText(const juce::String& line1, const juce::String& line2, const juce::String& badge = {}) {
        if (line1_ != line1 || line2_ != line2 || badge_ != badge) {
            line1_ = line1;
            line2_ = line2;
            badge_ = badge;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();

        // Dark olive-charcoal backlit LCD glass matching the real SPX91 screenshot
        juce::ColourGradient grad(
            juce::Colour(0xff3c4436), bounds.getX(), bounds.getY(),
            juce::Colour(0xff2e3629), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 2.0f);

        g.setColour(juce::Colour(0xff1e241b));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 2.0f, 1.2f);

        // 16 columns x 2 rows of authentic 5x7 HD44780 dot-matrix glyphs
        const auto area = bounds.reduced(8.0f, 7.0f);
        const float cellW = area.getWidth() / 16.0f;
        const float rowH  = area.getHeight() * 0.5f;

        drawDotMatrixLine(g, centerLine16(line1_), area.getX(), area.getY() + 1.0f, cellW, rowH - 3.0f);
        drawDotMatrixLine(g, padLine16(line2_),    area.getX(), area.getY() + rowH + 2.0f, cellW, rowH - 3.0f);
    }

private:
    static juce::String centerLine16(const juce::String& s) {
        juce::String t = s.trim().substring(0, 16);
        const int leftPad = std::max(0, (16 - t.length()) / 2);
        return (juce::String::repeatedString(" ", leftPad) + t).paddedRight(' ', 16).substring(0, 16);
    }

    static juce::String padLine16(const juce::String& s) {
        return s.substring(0, 16).paddedRight(' ', 16);
    }

    // Compact 5x7 HD44780 dot-matrix font (7 rows, 5 LSBs per row, MSB = leftmost dot)
    static std::array<uint8_t, 7> glyph5x7(char ch) noexcept {
        if (ch >= 'a' && ch <= 'z')
            ch = static_cast<char>(ch - 'a' + 'A');
        switch (ch) {
            case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
            case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
            case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
            case 'D': return {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C};
            case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
            case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
            case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
            case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
            case 'I': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
            case 'J': return {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C};
            case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
            case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
            case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
            case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
            case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
            case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
            case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
            case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
            case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
            case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
            case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
            case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
            case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11};
            case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
            case 'Y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
            case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
            case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
            case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
            case '2': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
            case '3': return {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E};
            case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
            case '5': return {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E};
            case '6': return {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E};
            case '7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
            case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
            case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C};
            case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
            case ',': return {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08};
            case ':': return {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00};
            case '=': return {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00};
            case '+': return {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00};
            case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
            case '%': return {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03};
            case '/': return {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10};
            case '&': return {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D};
            case '*': return {0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00};
            case '<': return {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02};
            case '>': return {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08};
            default:  return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        }
    }

    static void drawDotMatrixLine(juce::Graphics& g, const juce::String& text,
                                  float x0, float y0, float cellW, float cellH) {
        const float dotPitchX = (cellW - 1.8f) / 5.0f;
        const float dotPitchY = cellH / 7.0f;
        const float dotW = std::max(1.2f, dotPitchX * 0.78f);
        const float dotH = std::max(1.2f, dotPitchY * 0.78f);

        const juce::Colour litCol(0xffc3db72);
        const juce::Colour ghostCol(0x189db858);

        for (int col = 0; col < 16; ++col) {
            const char ch = (col < text.length()) ? static_cast<char>(text[col]) : ' ';
            // Render lowercase 'z', 's', 'd', 'k', 'm', 't' cleanly in authentic LCD style
            std::array<uint8_t, 7> rows = glyph5x7(ch);
            if (ch == 'z')      rows = {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F};
            else if (ch == 's') rows = {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E};
            else if (ch == 'm') rows = {0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11};
            else if (ch == 'k') rows = {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12};
            else if (ch == 'd') rows = {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F};
            else if (ch == 'c') rows = {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E};
            else if (ch == 't') rows = {0x08, 0x08, 0x1E, 0x08, 0x08, 0x09, 0x06};

            const float cx = x0 + static_cast<float>(col) * cellW + 0.9f;
            for (int r = 0; r < 7; ++r) {
                const uint8_t bits = rows[static_cast<size_t>(r)];
                const float dy = y0 + static_cast<float>(r) * dotPitchY;
                for (int b = 0; b < 5; ++b) {
                    const bool on = (bits & (1u << (4 - b))) != 0;
                    g.setColour(on ? litCol : ghostCol);
                    g.fillRect(cx + static_cast<float>(b) * dotPitchX, dy, dotW, dotH);
                }
            }
        }
    }

    juce::String line1_ = "SYMPHONIC";
    juce::String line2_ = "MOD.FRQ=  0.7Hz";
    juce::String badge_ = "31k";
};

//==============================================================================
// Authentic Vertical 7-Segment Yamaha SPX91 Input Level LED Meter (0 .. -30 dB)
//==============================================================================
class InputLedMeter final : public juce::Component {
public:
    void setLevel(float peakLinear, bool clip) {
        if (peakLinear > smoothedPeak_)
            smoothedPeak_ = peakLinear;
        else
            smoothedPeak_ *= 0.84f;

        if (clip)
            clipHoldFrames_ = 26;
        else if (clipHoldFrames_ > 0)
            --clipHoldFrames_;

        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();

        // Vertical recessed LED bar housing on left, crisp dB labels on right (just like screenshot)
        const float barBoxW = 19.0f;
        const juce::Rectangle<float> barBox(bounds.getX(), bounds.getY(), barBoxW, bounds.getHeight());
        g.setColour(juce::Colour(0xff1e2022));
        g.fillRect(barBox);
        g.setColour(juce::Colour(0xff34373b));
        g.drawRect(barBox, 0.9f);

        // Top-to-bottom thresholds matching screenshot: 0, -3, -6, -10, -15, -20, -30
        static constexpr std::array<float, 7> kThreshDb = {-0.2f, -3.0f, -6.0f, -10.0f, -15.0f, -20.0f, -30.0f};
        static constexpr std::array<const char*, 7> kLabels = {"0", "-3", "-6", "-10", "-15", "-20", "-30"};

        const float db = (smoothedPeak_ > 1.0e-5f) ? (20.0f * std::log10(smoothedPeak_)) : -90.0f;
        const float padY = 4.0f;
        const float availH = bounds.getHeight() - padY * 2.0f;
        const float stepH = availH / 7.0f;
        const float ledH = std::max(4.5f, stepH * 0.56f);
        const float ledW = barBoxW - 6.0f;

        g.setFont(juce::Font(juce::FontOptions(7.8f, juce::Font::bold)));

        for (int i = 0; i < 7; ++i) {
            const float cy = bounds.getY() + padY + (static_cast<float>(i) + 0.5f) * stepH;
            const juce::Rectangle<float> ledRect(barBox.getX() + 3.0f, cy - ledH * 0.5f, ledW, ledH);

            const bool lit = (i == 0)
                ? (clipHoldFrames_ > 0 || db >= kThreshDb[0])
                : (db >= kThreshDb[static_cast<size_t>(i)]);

            // Top bar red (0 dB), -3 dB warm amber, -6..-30 green; unlit neutral dark grey
            juce::Colour onCol = (i == 0) ? juce::Colour(0xffff2b24) :
                                 (i == 1) ? juce::Colour(0xffffa826) : juce::Colour(0xff2ce864);
            juce::Colour offCol(0xff3c3f42);

            if (lit) {
                g.setColour(onCol.withAlpha(0.36f));
                g.fillRoundedRectangle(ledRect.expanded(1.6f, 1.2f), 1.5f);
                g.setColour(onCol);
                g.fillRect(ledRect);
            } else {
                g.setColour(offCol);
                g.fillRect(ledRect);
            }

            // Crisp white dB label to the right of each LED bar
            g.setColour(juce::Colour(0xffd2d6dc));
            g.drawText(kLabels[static_cast<size_t>(i)],
                       juce::Rectangle<float>(barBox.getRight() + 4.0f, cy - 5.5f, bounds.getWidth() - barBoxW - 4.0f, 11.0f),
                       juce::Justification::centredLeft, false);
        }
    }

private:
    float smoothedPeak_   = 0.0f;
    int   clipHoldFrames_ = 0;
};

} // namespace spx91
