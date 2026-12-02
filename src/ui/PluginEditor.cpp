#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr std::array<const char*, 5> kSlotParamIds = {
    ParamIds::param1, ParamIds::param2, ParamIds::param3, ParamIds::param4, ParamIds::param5
};

void drawRackEar(juce::Graphics& g, juce::Rectangle<float> r) {
    juce::ColourGradient earGrad(juce::Colour(0xff23262b), r.getX(), r.getY(),
                                 juce::Colour(0xff14161a), r.getRight(), r.getY(), false);
    g.setGradientFill(earGrad);
    g.fillRect(r);

    g.setColour(juce::Colour(0xff383d45));
    g.drawLine(r.getRight() - 0.5f, r.getY(), r.getRight() - 0.5f, r.getBottom(), 1.0f);
    g.drawLine(r.getX() + 0.5f, r.getY(), r.getX() + 0.5f, r.getBottom(), 1.0f);

    const float slotW = 13.0f;
    const float slotH = 6.5f;
    const float cx = r.getCentreX();
    for (float sy : {32.0f, 124.0f}) {
        const juce::Rectangle<float> slot(cx - slotW * 0.5f, sy - slotH * 0.5f, slotW, slotH);
        g.setColour(juce::Colour(0xff08090b));
        g.fillRoundedRectangle(slot, slotH * 0.5f);
        g.setColour(juce::Colour(0xff4a505a));
        g.drawRoundedRectangle(slot, slotH * 0.5f, 1.0f);
    }
}

// Renders the YAMAHA wordmark above the exact Figma SPX91 SVG vector logo (425 x 72)
void drawYamahaSpx91Logo(juce::Graphics& g, juce::Rectangle<float> box) {
    // Upper bold condensed white "YAMAHA"
    const auto yamahaRect = box.withHeight(box.getHeight() * 0.48f);
    g.saveState();
    const float ycx = yamahaRect.getCentreX();
    const float ycy = yamahaRect.getCentreY();
    g.addTransform(juce::AffineTransform::translation(-ycx, -ycy)
                       .scaled(0.84f, 1.08f)
                       .translated(ycx, ycy + 1.0f));
    g.setFont(juce::Font(juce::FontOptions(17.5f, juce::Font::bold)));
    g.setColour(juce::Colour(0xffeaedf0));
    g.drawText("YAMAHA", yamahaRect.expanded(12.0f, 0.0f), juce::Justification::centred, false);
    g.restoreState();

    // Parse & cache the exact Figma SPX91 SVG paths (viewBox 0 0 425 72) once
    struct Spx91SvgPaths {
        juce::Path pS, pP, pX, p9, p1;
        Spx91SvgPaths() {
            pS = juce::Drawable::parseSVGPath(
                "M81 0H18C6 0 1.04167 5 1.125 15L0.625 27C0.5 36 6.75 42 17.75 42H61.75"
                "L61.4583 55C61.0833 58 59.2917 59 55.2917 59H0.291667L0 72H62"
                "C73 72 77.9583 67 78.875 57L78.9583 43C79.0833 34 73.0417 29 62.0417 29"
                "H18.0417L18.5417 17C18.9167 14 20.7083 13 24.7083 13H80.7083L81 0Z");
            pP = juce::Drawable::parseSVGPath(
                "M96 0H155C169 0 175 6 175.958 19L175.875 33C176.167 44 169.208 49 157.208 49"
                "H112.208L112 72H96V36H152.5C157.5 36 160.083 34 160.25 30L160.167 20"
                "C160.125 15 157.708 13 152.708 13H96V0Z");
            pX = juce::Drawable::parseSVGPath(
                "M185 0H205L228 24L251 0H273L239.292 35L274 72H254L229.583 46L205 72H183L218.292 35L185 0Z");
            p9 = juce::Drawable::parseSVGPath(
                "M300 0H350C364 0 370.458 7 370.167 20L370.25 54C370.75 66 365 72 352 72"
                "H292L292.292 59H347.292C352.292 59 354.875 57 355.042 53L355.375 45"
                "H308.375C294.375 45 288.125 39 288.417 26L288.542 17C288.25 6 292 0 300 0Z"
                "M307.708 13C304.708 13 303.125 15 302.958 19L302.208 25C302.25 30 304.667 32 309.667 32"
                "H355.667L355.167 20C355.125 15 352.708 13 347.708 13H307.708Z");
            p9.setUsingNonZeroWinding(false); // fill-rule="evenodd"
            p1 = juce::Drawable::parseSVGPath(
                "M406 0H425V72H408L408.333 16L386.625 27L386.5 12L406 0Z");
        }
    };
    static const Spx91SvgPaths svg;

    // Fit 425 x 72 SVG cleanly inside the lower half of the logo area
    const auto logoRect = box.withTrimmedTop(box.getHeight() * 0.50f);
    const float scale = std::min(logoRect.getWidth() / 425.0f, logoRect.getHeight() / 72.0f);
    const float drawW = 425.0f * scale;
    const float drawH = 72.0f * scale;
    const float tx = logoRect.getCentreX() - drawW * 0.5f;
    const float ty = logoRect.getCentreY() - drawH * 0.5f;

    const juce::Colour spxMint(0xff85b9a1);
    const auto xform = juce::AffineTransform::scale(scale).translated(tx, ty);

    g.saveState();
    g.addTransform(xform);
    g.setColour(spxMint);

    // Filled S, P, X
    g.fillPath(svg.pS);
    g.fillPath(svg.pP);
    g.fillPath(svg.pX);

    // Inside-stroked '9' (exact equivalent of Figma <mask> + stroke-width="4")
    {
        g.saveState();
        g.reduceClipRegion(svg.p9);
        g.strokePath(svg.p9, juce::PathStrokeType(4.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        g.restoreState();
    }

    // Inside-stroked '1' (exact equivalent of Figma <mask> + stroke-width="4")
    {
        g.saveState();
        g.reduceClipRegion(svg.p1);
        g.strokePath(svg.p1, juce::PathStrokeType(4.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        g.restoreState();
    }

    g.restoreState();
}

void configureSquareHwButton(juce::TextButton& b, bool hasTopLed, int arrowDir = 0) {
    b.getProperties().set("isSquareHw", true);
    b.getProperties().set("hasTopLed", hasTopLed);
    b.getProperties().set("arrowDir", arrowDir);
}

} // namespace

//==============================================================================
Spx91AudioProcessorEditor::Spx91AudioProcessorEditor(Spx91AudioProcessor& p)
    : AudioProcessorEditor(&p), processor_(p)
{
    setLookAndFeel(&lookAndFeel_);

    auto& apvts = processor_.getAPVTS();

    addAndMakeVisible(programLed_);
    addAndMakeVisible(lcdDisplay_);
    addAndMakeVisible(inputMeter_);

    auto setupKnob = [this](juce::Slider& s, bool cyanAccent, bool visibleInitially) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setVelocityBasedMode(false);
        s.getProperties().set("cyanAccent", cyanAccent);
        addChildComponent(s);
        s.setVisible(visibleInitially);
    };

    // Top-deck Input Level knob (always visible on left of black display window)
    setupKnob(inputKnob_, false, true);
    inputKnob_.getProperties().set("isYamahaInputKnob", true);
    inputAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamIds::inputGain, inputKnob_);

    // Top-deck square -20dB pad switch
    configureSquareHwButton(padButton_, true);
    padButton_.setClickingTogglesState(true);
    addAndMakeVisible(padButton_);
    padAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, ParamIds::padMinus20, padButton_);

    // =========================================================================
    // TOP 1U SQUARE CROSS-CONFIGURATION HARDWARE BUTTONS (matching SPX91 photo)
    // =========================================================================

    // Cluster 1: PARAMETER | [UP / DOWN] | BALANCE
    configureSquareHwButton(paramModeBtn_, true);
    paramModeBtn_.setClickingTogglesState(false);
    paramModeBtn_.setToggleState(true, juce::dontSendNotification);
    paramModeBtn_.onClick = [this] {
        if (editMode_ != EditMode::Parameter) {
            editMode_ = EditMode::Parameter;
        } else {
            const auto& spec = spx91::getProgramSpec(processor_.getActiveProgramIndex());
            for (int tries = 0; tries < 5; ++tries) {
                focusedParamSlot_ = (focusedParamSlot_ + 1) % 5;
                if (spec.params[static_cast<size_t>(focusedParamSlot_)].active)
                    break;
            }
        }
        paramModeBtn_.setToggleState(true, juce::dontSendNotification);
        balanceModeBtn_.setToggleState(false, juce::dontSendNotification);
        updateLcdDisplay();
        repaint();
    };

    configureSquareHwButton(valUpBtn_, false, +1);
    valUpBtn_.onClick = [this] { stepActiveEditValue(+1); };

    configureSquareHwButton(valDownBtn_, false, -1);
    valDownBtn_.onClick = [this] { stepActiveEditValue(-1); };

    configureSquareHwButton(balanceModeBtn_, true);
    balanceModeBtn_.setClickingTogglesState(false);
    balanceModeBtn_.onClick = [this] {
        if (editMode_ == EditMode::Balance)
            editMode_ = EditMode::OutputLevel;
        else
            editMode_ = EditMode::Balance;
        paramModeBtn_.setToggleState(false, juce::dontSendNotification);
        balanceModeBtn_.setToggleState(true, juce::dontSendNotification);
        updateLcdDisplay();
        repaint();
    };

    // Cluster 2: STORE | [UP / DOWN] | RECALL
    configureSquareHwButton(storeBtn_, true);
    storeBtn_.onClick = [this] { handleStorePressed(); };

    configureSquareHwButton(memUpBtn_, false, +1);
    memUpBtn_.onClick = [this] { stepProgram(+1); };

    configureSquareHwButton(memDownBtn_, false, -1);
    memDownBtn_.onClick = [this] { stepProgram(-1); };

    configureSquareHwButton(recallBtn_, true);
    recallBtn_.onClick = [this] {
        recallFlashFrames_ = 16;
        recallBtn_.getProperties().set("ledFlash", true);
        recallBtn_.repaint();
        selectProgramWithRecall(processor_.getActiveProgramIndex());
    };

    // Cluster 3: UTILITY | [FOOT TRIGGER / BYPASS]
    configureSquareHwButton(utilityBtn_, true);
    utilityBtn_.setClickingTogglesState(true);
    utilityBtn_.setToggleState(false, juce::dontSendNotification);
    utilityBtn_.onClick = [this] {
        utilityExpanded_ = utilityBtn_.getToggleState();
        updateDrawerVisibility();
        setSize(kPanelWidth, utilityExpanded_ ? kExpandedHeight : kCollapsedHeight);
        repaint();
    };

    configureSquareHwButton(footTriggerBtn_, true);
    footTriggerBtn_.onStateChange = [this] {
        const bool down = footTriggerBtn_.isDown();
        footTriggerBtn_.setToggleState(down, juce::dontSendNotification);
        if (auto* param = processor_.getAPVTS().getParameter(ParamIds::trigger))
            param->setValueNotifyingHost(down ? 1.0f : 0.0f);
    };

    configureSquareHwButton(bypassBtn_, true);
    bypassBtn_.setClickingTogglesState(true);
    bypassAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, ParamIds::bypass, bypassBtn_);

    for (auto* b : {&paramModeBtn_, &valUpBtn_, &valDownBtn_, &balanceModeBtn_,
                    &storeBtn_, &memUpBtn_, &memDownBtn_, &recallBtn_,
                    &utilityBtn_, &footTriggerBtn_, &bypassBtn_}) {
        addAndMakeVisible(*b);
    }

    // =========================================================================
    // COLLAPSIBLE BOTTOM UTILITY DRAWER CONTROLS (collapsed by default)
    // =========================================================================
    setupKnob(balanceKnob_, true, false);
    setupKnob(outputKnob_, false, false);
    balanceAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamIds::balance, balanceKnob_);
    outputAtt_  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamIds::outputGain, outputKnob_);
    balanceKnob_.onValueChange = [this] { updateLcdDisplay(); };
    outputKnob_.onValueChange  = [this] { updateLcdDisplay(); };

    for (auto* lbl : {&balanceValLabel_, &outputValLabel_}) {
        lbl->setJustificationType(juce::Justification::centred);
        lbl->setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold)));
        lbl->setColour(juce::Label::textColourId, juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent));
        addChildComponent(*lbl);
    }

    for (int i = 0; i < 5; ++i) {
        auto& knob = paramKnobs_[static_cast<size_t>(i)];
        setupKnob(knob, i < 2, false);
        knob.onDragStart = [this, i] {
            focusedParamSlot_ = i;
            editMode_ = EditMode::Parameter;
            paramModeBtn_.setToggleState(true, juce::dontSendNotification);
            balanceModeBtn_.setToggleState(false, juce::dontSendNotification);
            updateLcdDisplay();
            repaint();
        };
        knob.onValueChange = [this, i] {
            focusedParamSlot_ = i;
            updateLcdDisplay();
        };
        paramAtts_[static_cast<size_t>(i)] =
            std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
                apvts, kSlotParamIds[static_cast<size_t>(i)], knob);

        auto& nameLbl = paramNameLabels_[static_cast<size_t>(i)];
        nameLbl.setJustificationType(juce::Justification::centred);
        nameLbl.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        nameLbl.setColour(juce::Label::textColourId, juce::Colour(spx91::Spx91LookAndFeel::kSilkWhite));
        addChildComponent(nameLbl);

        auto& valLbl = paramValueLabels_[static_cast<size_t>(i)];
        valLbl.setJustificationType(juce::Justification::centred);
        valLbl.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold)));
        valLbl.setColour(juce::Label::textColourId, juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent));
        addChildComponent(valLbl);
    }

    for (int i = 0; i < spx91::kTotalPresets; ++i) {
        const auto& spec = spx91::getProgramSpec(i);
        const juce::String tag = spec.isUserPreset ? " [USR]" : "";
        presetCombo_.addItem(juce::String(spec.number).paddedLeft('0', 2) + "  " + spec.name + tag, i + 1);
    }
    presetCombo_.onChange = [this] {
        if (suppressComboCb_)
            return;
        const int idx = presetCombo_.getSelectedId() - 1;
        if (idx >= 0 && idx < spx91::kTotalPresets)
            selectProgramWithRecall(idx);
    };
    addChildComponent(presetCombo_);

    btnSymphonic15_.getProperties().set("isHero", true);
    btnSymphonic15_.onClick   = [this] { selectProgramWithRecall(14); };
    btnNevermindBass_.onClick = [this] { selectProgramWithRecall(30); };
    btnNevermindGtr_.onClick  = [this] { selectProgramWithRecall(31); };
    btnNevermindVox_.onClick  = [this] { selectProgramWithRecall(32); };
    for (auto* b : {&btnSymphonic15_, &btnNevermindBass_, &btnNevermindGtr_, &btnNevermindVox_})
        addChildComponent(*b);

    converterCombo_.addItem("SPX91 (31.25kHz / 12kHz)", 1);
    converterCombo_.addItem("SPX91II (31.25kHz '87)",   2);
    converterCombo_.addItem("Clean (Host Rate)",        3);
    addChildComponent(converterCombo_);
    converterAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, ParamIds::converter, converterCombo_);

    inputModeCombo_.addItem("Mono In (SPX91 HW)", 1);
    inputModeCombo_.addItem("Stereo In",          2);
    addChildComponent(inputModeCombo_);
    inputModeAtt_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, ParamIds::inputMode, inputModeCombo_);

    utilityExpanded_ = false;
    updateDrawerVisibility();
    setSize(kPanelWidth, kCollapsedHeight);

    syncUiFromProcessor(true);
    startTimerHz(30);
}

Spx91AudioProcessorEditor::~Spx91AudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

//==============================================================================
void Spx91AudioProcessorEditor::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();

    // Base chassis matte-black brushed anodized aluminum
    juce::ColourGradient chassisGrad(
        juce::Colour(0xff23262c), 0.0f, 0.0f,
        juce::Colour(0xff14161a), 0.0f, static_cast<float>(kCollapsedHeight), false);
    g.setGradientFill(chassisGrad);
    g.fillRect(bounds.withHeight(static_cast<float>(kCollapsedHeight)));

    if (utilityExpanded_) {
        g.setColour(juce::Colour(0xff121418));
        g.fillRect(bounds.withTrimmedTop(static_cast<float>(kCollapsedHeight)));
    }

    // Brushed horizontal aluminum grain on top 1U rack faceplate
    g.setColour(juce::Colour(0x08ffffff));
    for (int y = 2; y < kCollapsedHeight; y += 3)
        g.drawHorizontalLine(y, 24.0f, static_cast<float>(kPanelWidth - 24));

    // Left & Right 1U rack ears
    drawRackEar(g, juce::Rectangle<float>(0.0f, 0.0f, 24.0f, bounds.getHeight()));
    drawRackEar(g, juce::Rectangle<float>(bounds.getWidth() - 24.0f, 0.0f, 24.0f, bounds.getHeight()));

    // Left Analog Input Section labels (INPUT above, 0 / 10 below like real SPX91)
    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(juce::Colour(0xffe2e6ea));
    g.drawText("INPUT", 38, 12, 62, 13, juce::Justification::centred, false);
    g.setFont(juce::Font(juce::FontOptions(8.8f, juce::Font::bold)));
    g.drawText("0",  43, 85, 16, 12, juce::Justification::centred, false);
    g.drawText("10", 78, 85, 18, 12, juce::Justification::centred, false);

    // =========================================================================
    // UNIFIED PITCH-BLACK SPX91 DISPLAY PANEL (Logo + Vertical Meter + Slanted Memory + Wide LCD)
    // =========================================================================
    const juce::Rectangle<float> blackPanel(120.0f, 20.0f, 572.0f, 116.0f);
    g.setColour(juce::Colour(0xff050607));
    g.fillRoundedRectangle(blackPanel, 2.5f);

    // Subtle dark metallic trim bevel around the glossy black glass panel
    g.setColour(juce::Colour(0xff34383f));
    g.drawRoundedRectangle(blackPanel, 2.5f, 1.1f);
    g.setColour(juce::Colour(0x14ffffff));
    g.drawHorizontalLine(static_cast<int>(blackPanel.getY()) + 1, blackPanel.getX() + 3.0f, blackPanel.getRight() - 3.0f);

    // 1) Recreated YAMAHA / SPX91 Logo inside left of black panel
    drawYamahaSpx91Logo(g, juce::Rectangle<float>(136.0f, 46.0f, 108.0f, 54.0f));

    // 2) "MEMORY" silkscreen label centered directly under the slanted 7-segment LED inside the black panel
    g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
    g.setColour(juce::Colour(0xffd6dae0));
    g.drawText("MEMORY", 324, 108, 66, 14, juce::Justification::centred, false);

    // =========================================================================
    // EXPANDED BOTTOM UTILITY & DIRECT-EDIT DRAWER
    // =========================================================================
    if (!utilityExpanded_)
        return;

    const float splitY = static_cast<float>(kCollapsedHeight);
    g.setColour(juce::Colour(0xff090a0c));
    g.fillRect(24.0f, splitY, bounds.getWidth() - 48.0f, 2.0f);
    g.setColour(juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent).withAlpha(0.75f));
    g.fillRect(24.0f, splitY + 2.0f, bounds.getWidth() - 48.0f, 1.5f);

    const juce::Rectangle<float> paramCard(36.0f, 168.0f, 470.0f, 156.0f);
    const juce::Rectangle<float> mixCard(518.0f, 168.0f, 180.0f, 156.0f);
    const juce::Rectangle<float> studioCard(710.0f, 168.0f, 394.0f, 156.0f);

    for (const auto& card : {paramCard, mixCard, studioCard}) {
        g.setColour(juce::Colour(0xff171a1f));
        g.fillRoundedRectangle(card, 4.0f);
        g.setColour(juce::Colour(0xff2c313a));
        g.drawRoundedRectangle(card, 4.0f, 1.0f);
    }

    auto drawHeader = [&](int x, int y, int w, const char* txt) {
        g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
        g.setColour(juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent));
        g.drawText(txt, x, y, w, 13, juce::Justification::centredLeft, false);
    };

    drawHeader(48,  175, 380, "DIRECT PARAMETER EDIT  (CONTEXT-MAPPED)");
    drawHeader(530, 175, 150, "ANALOG MIX / OUT");
    drawHeader(722, 175, 340, "UTILITY  //  PRESET BANK & CONVERTER");

    const auto& spec = spx91::getProgramSpec(processor_.getActiveProgramIndex());
    if (editMode_ == EditMode::Parameter && focusedParamSlot_ >= 0 && focusedParamSlot_ < 5 &&
        spec.params[static_cast<size_t>(focusedParamSlot_)].active) {
        const float sx = 46.0f + static_cast<float>(focusedParamSlot_) * 90.0f;
        g.setColour(juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent).withAlpha(0.28f));
        g.drawRoundedRectangle(sx, 194.0f, 84.0f, 118.0f, 3.5f, 1.2f);
    }

    g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
    g.setColour(juce::Colour(spx91::Spx91LookAndFeel::kSilkWhite));
    g.drawText("BALANCE", 530, 198, 72, 14, juce::Justification::centred, false);
    g.drawText("OUTPUT",  614, 198, 72, 14, juce::Justification::centred, false);

    g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
    g.setColour(juce::Colour(spx91::Spx91LookAndFeel::kSilkDim));
    g.drawText("CONVERTER ENGINE", 722, 278, 170, 12, juce::Justification::centredLeft, false);
    g.drawText("INPUT ROUTING",    916, 278, 160, 12, juce::Justification::centredLeft, false);
}

void Spx91AudioProcessorEditor::resized() {
    // =========================================================================
    // TOP 1U RACK FACEPLATE (1140 x 156)
    // =========================================================================

    // Far-left Input knob + square -20dB switch
    inputKnob_.setBounds(39, 25, 60, 60);
    padButton_.setBounds(51, 102, 36, 36);

    // Inside Unified Black Display Panel (x = 120 .. 692, y = 20 .. 136):
    // - YAMAHA / SPX91 logo painted at x = 136 .. 244
    // - Vertical 7-LED Input Meter + 0..-30 dB labels at x = 264 .. 308
    // - Slanted 2-Digit Red 7-Segment MEMORY LED at x = 324 .. 390
    // - Wide 16x2 Olive Dot-Matrix LCD at x = 414 .. 674 (260 x 64)
    inputMeter_.setBounds(264, 29, 44, 98);
    programLed_.setBounds(324, 41, 66, 63);
    lcdDisplay_.setBounds(414, 40, 260, 64);

    // Authentic Square Cross-Configuration Button Matrix (44 x 44 squares)
    constexpr int S   = 44;
    constexpr int gH  = 4;
    constexpr int gV  = 4;
    constexpr int gC  = 14;
    constexpr int yT  = 34;
    constexpr int yB  = yT + S + gV;       // 82
    constexpr int yM  = yT + (S + gV) / 2; // 58 (exact vertical center of the cross)

    // Cross 1: PARAMETER | [UP / DOWN] | BALANCE
    const int c1x = 706;
    paramModeBtn_.setBounds(  c1x,                 yM, S, S);
    valUpBtn_.setBounds(      c1x + (S + gH),      yT, S, S);
    valDownBtn_.setBounds(    c1x + (S + gH),      yB, S, S);
    balanceModeBtn_.setBounds(c1x + 2 * (S + gH),  yM, S, S);

    // Cross 2: STORE | [UP / DOWN] | RECALL
    const int c2x = c1x + 3 * S + 2 * gH + gC; // 860
    storeBtn_.setBounds(      c2x,                 yM, S, S);
    memUpBtn_.setBounds(      c2x + (S + gH),      yT, S, S);
    memDownBtn_.setBounds(    c2x + (S + gH),      yB, S, S);
    recallBtn_.setBounds(     c2x + 2 * (S + gH),  yM, S, S);

    // Cluster 3: UTILITY | [FOOT TRIGGER / BYPASS]
    const int c3x = c2x + 3 * S + 2 * gH + gC; // 1014
    utilityBtn_.setBounds(    c3x,                 yM, S, S);
    footTriggerBtn_.setBounds(c3x + (S + gH),      yT, S, S);
    bypassBtn_.setBounds(     c3x + (S + gH),      yB, S, S);

    // =========================================================================
    // BOTTOM COLLAPSIBLE UTILITY DRAWER (y = 168 .. 324)
    // =========================================================================
    for (int i = 0; i < 5; ++i) {
        const int sx = 48 + i * 90;
        paramNameLabels_[static_cast<size_t>(i)].setBounds(sx, 198, 80, 14);
        paramKnobs_[static_cast<size_t>(i)].setBounds(sx + 9, 215, 62, 62);
        paramValueLabels_[static_cast<size_t>(i)].setBounds(sx, 282, 80, 16);
    }

    balanceKnob_.setBounds(535, 215, 62, 62);
    outputKnob_.setBounds(619,  215, 62, 62);
    balanceValLabel_.setBounds(530, 282, 72, 16);
    outputValLabel_.setBounds(614,  282, 72, 16);

    presetCombo_.setBounds(722, 194, 370, 24);

    btnSymphonic15_.setBounds(722,   224, 182, 22);
    btnNevermindBass_.setBounds(910, 224, 182, 22);
    btnNevermindGtr_.setBounds(722,  250, 182, 22);
    btnNevermindVox_.setBounds(910,  250, 182, 22);

    converterCombo_.setBounds(722, 291, 188, 24);
    inputModeCombo_.setBounds(916, 291, 176, 24);
}

void Spx91AudioProcessorEditor::updateDrawerVisibility() {
    for (int i = 0; i < 5; ++i) {
        paramKnobs_[static_cast<size_t>(i)].setVisible(utilityExpanded_);
        paramNameLabels_[static_cast<size_t>(i)].setVisible(utilityExpanded_);
        paramValueLabels_[static_cast<size_t>(i)].setVisible(utilityExpanded_);
    }
    balanceKnob_.setVisible(utilityExpanded_);
    outputKnob_.setVisible(utilityExpanded_);
    balanceValLabel_.setVisible(utilityExpanded_);
    outputValLabel_.setVisible(utilityExpanded_);
    presetCombo_.setVisible(utilityExpanded_);
    converterCombo_.setVisible(utilityExpanded_);
    inputModeCombo_.setVisible(utilityExpanded_);
    btnSymphonic15_.setVisible(utilityExpanded_);
    btnNevermindBass_.setVisible(utilityExpanded_);
    btnNevermindGtr_.setVisible(utilityExpanded_);
    btnNevermindVox_.setVisible(utilityExpanded_);
}

//==============================================================================
void Spx91AudioProcessorEditor::timerCallback() {
    const auto m = processor_.consumeMeters();
    inputMeter_.setLevel(m.inputPeak, m.clip);
    lfoPulsePhase_ = m.lfoPhase;

    if (storeFlashFrames_ > 0) {
        --storeFlashFrames_;
        if (storeFlashFrames_ == 0) {
            storeBtn_.getProperties().set("ledFlash", false);
            storeBtn_.repaint();
        }
    }
    if (recallFlashFrames_ > 0) {
        --recallFlashFrames_;
        if (recallFlashFrames_ == 0) {
            recallBtn_.getProperties().set("ledFlash", false);
            recallBtn_.repaint();
        }
    }

    syncUiFromProcessor(false);
}

void Spx91AudioProcessorEditor::syncUiFromProcessor(bool forceAll) {
    const int progIdx = processor_.getActiveProgramIndex();
    const auto& spec = spx91::getProgramSpec(progIdx);

    if (forceAll || progIdx != lastProgramIndex_) {
        lastProgramIndex_ = progIdx;
        programLed_.setNumber(spec.number, spec.isUserPreset);

        suppressComboCb_ = true;
        presetCombo_.setSelectedId(progIdx + 1, juce::dontSendNotification);
        suppressComboCb_ = false;

        btnSymphonic15_.setToggleState(progIdx == spx91::kDefaultPresetIndex, juce::dontSendNotification);
        btnNevermindBass_.setToggleState(progIdx == 30, juce::dontSendNotification);
        btnNevermindGtr_.setToggleState(progIdx == 31, juce::dontSendNotification);
        btnNevermindVox_.setToggleState(progIdx == 32, juce::dontSendNotification);

        if (!spec.params[static_cast<size_t>(focusedParamSlot_)].active)
            focusedParamSlot_ = 0;

        for (int i = 0; i < 5; ++i) {
            const auto& slot = spec.params[static_cast<size_t>(i)];
            paramKnobs_[static_cast<size_t>(i)].setEnabled(slot.active);
            paramKnobs_[static_cast<size_t>(i)].setAlpha(slot.active ? 1.0f : 0.30f);
            paramNameLabels_[static_cast<size_t>(i)].setText(slot.active ? slot.shortLabel : "FIXED ROM", juce::dontSendNotification);
            paramNameLabels_[static_cast<size_t>(i)].setColour(
                juce::Label::textColourId,
                slot.active ? juce::Colour(spx91::Spx91LookAndFeel::kSilkWhite)
                            : juce::Colour(0xff525861));
        }
        repaint();
    }

    for (int i = 0; i < 5; ++i) {
        const auto& slot = spec.params[static_cast<size_t>(i)];
        if (slot.active) {
            const float val = spx91::normToParamValue(slot, processor_.getParamNorm(i));
            paramValueLabels_[static_cast<size_t>(i)].setText(spx91::formatParamValue(slot, val), juce::dontSendNotification);
            paramValueLabels_[static_cast<size_t>(i)].setColour(juce::Label::textColourId, juce::Colour(spx91::Spx91LookAndFeel::kCyanAccent));
        } else {
            paramValueLabels_[static_cast<size_t>(i)].setText("---", juce::dontSendNotification);
            paramValueLabels_[static_cast<size_t>(i)].setColour(juce::Label::textColourId, juce::Colour(0xff464c54));
        }
    }

    const int balPct = static_cast<int>(std::lround(balanceKnob_.getValue() * 100.0));
    balanceValLabel_.setText(juce::String(balPct) + "%", juce::dontSendNotification);

    const float outDb = static_cast<float>(outputKnob_.getValue());
    outputValLabel_.setText((outDb > 0.05f ? "+" : "") + juce::String(outDb, 1) + "dB", juce::dontSendNotification);

    updateLcdDisplay();
}

void Spx91AudioProcessorEditor::updateLcdDisplay() {
    const int progIdx = processor_.getActiveProgramIndex();
    const auto& spec = spx91::getProgramSpec(progIdx);

    juce::String line1 = juce::String(spec.name).toUpperCase();
    juce::String line2;

    if (storeFlashFrames_ > 0) {
        line2 = "** STORED RAM **";
    } else if (editMode_ == EditMode::Balance) {
        const int balPct = static_cast<int>(std::lround(balanceKnob_.getValue() * 100.0));
        line2 = "BALANCE=    " + juce::String(balPct).paddedLeft(' ', 3) + "%";
    } else if (editMode_ == EditMode::OutputLevel) {
        const float outDb = static_cast<float>(outputKnob_.getValue());
        const juce::String dbStr = (outDb > 0.05f ? "+" : "") + juce::String(outDb, 1) + "dB";
        const int pad = std::max(1, 16 - 9 - dbStr.length());
        line2 = "OUT LVL=" + juce::String::repeatedString(" ", pad) + dbStr;
    } else {
        const auto& slot = spec.params[static_cast<size_t>(focusedParamSlot_)];
        if (slot.active) {
            const float val = spx91::normToParamValue(slot, processor_.getParamNorm(focusedParamSlot_));
            const juce::String valStr = spx91::formatParamValue(slot, val);
            // Match authentic SPX91 screenshot style: "MOD.FRQ=  0.7Hz"
            juce::String pName = juce::String(slot.name);
            if (pName == "MOD.FREQ")
                pName = "MOD.FRQ";
            const juce::String prefix = pName + "=";
            const int pad = std::max(1, 16 - prefix.length() - valStr.length());
            line2 = prefix + juce::String::repeatedString(" ", pad) + valStr;
        } else {
            const int balPct = static_cast<int>(std::lround(balanceKnob_.getValue() * 100.0));
            line2 = "BALANCE=    " + juce::String(balPct).paddedLeft(' ', 3) + "%";
        }
    }

    const int convIdx = converterCombo_.getSelectedId() - 1;
    const juce::String badge = (convIdx == 2) ? "HOST" : ((convIdx == 1) ? "SPX2" : "31k");
    lcdDisplay_.setText(line1, line2, badge);
}

void Spx91AudioProcessorEditor::selectProgramWithRecall(int index) {
    processor_.recallProgramDefaults(index);
    if (auto it = sessionRam_.find(index); it != sessionRam_.end() && recallFlashFrames_ == 0) {
        for (int i = 0; i < 5; ++i)
            processor_.setParamNorm(i, it->second.paramNorm[static_cast<size_t>(i)]);
        if (auto* bParam = processor_.getAPVTS().getParameter(ParamIds::balance)) {
            bParam->beginChangeGesture();
            bParam->setValueNotifyingHost(it->second.balance);
            bParam->endChangeGesture();
        }
    }
    focusedParamSlot_ = 0;
    syncUiFromProcessor(true);
}

void Spx91AudioProcessorEditor::handleStorePressed() {
    const int idx = processor_.getActiveProgramIndex();
    StoredSlot slot;
    for (int i = 0; i < 5; ++i)
        slot.paramNorm[static_cast<size_t>(i)] = processor_.getParamNorm(i);
    slot.balance = static_cast<float>(balanceKnob_.getValue());
    sessionRam_[idx] = slot;

    storeFlashFrames_ = 26;
    storeBtn_.getProperties().set("ledFlash", true);
    storeBtn_.repaint();
    updateLcdDisplay();
}

void Spx91AudioProcessorEditor::stepProgram(int delta) {
    int next = processor_.getActiveProgramIndex() + delta;
    if (next < 0)
        next = spx91::kTotalPresets - 1;
    else if (next >= spx91::kTotalPresets)
        next = 0;
    selectProgramWithRecall(next);
}

void Spx91AudioProcessorEditor::stepActiveEditValue(int direction) {
    if (editMode_ == EditMode::Balance) {
        if (auto* p = processor_.getAPVTS().getParameter(ParamIds::balance)) {
            const float cur = p->getValue();
            p->beginChangeGesture();
            p->setValueNotifyingHost(std::clamp(cur + static_cast<float>(direction) * 0.02f, 0.0f, 1.0f));
            p->endChangeGesture();
        }
        syncUiFromProcessor(false);
        return;
    }

    if (editMode_ == EditMode::OutputLevel) {
        if (auto* p = processor_.getAPVTS().getParameter(ParamIds::outputGain)) {
            const float cur = p->getValue();
            p->beginChangeGesture();
            p->setValueNotifyingHost(std::clamp(cur + static_cast<float>(direction) * (1.0f / 36.0f), 0.0f, 1.0f));
            p->endChangeGesture();
        }
        syncUiFromProcessor(false);
        return;
    }

    const auto& spec = spx91::getProgramSpec(processor_.getActiveProgramIndex());
    const auto& slot = spec.params[static_cast<size_t>(focusedParamSlot_)];
    if (!slot.active)
        return;

    const float cur = processor_.getParamNorm(focusedParamSlot_);
    const float step = (slot.format == spx91::ParamFormat::ErType ||
                        slot.format == spx91::ParamFormat::GateType ||
                        slot.format == spx91::ParamFormat::PanDir)
        ? (1.0f / std::max(1.0f, slot.maxVal - slot.minVal))
        : 0.025f;
    processor_.setParamNorm(focusedParamSlot_, std::clamp(cur + static_cast<float>(direction) * step, 0.0f, 1.0f));
    syncUiFromProcessor(false);
}
