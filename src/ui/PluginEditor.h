#pragma once

#include "../PluginProcessor.h"
#include "Spx91Displays.h"
#include "Spx91LookAndFeel.h"

#include <array>
#include <map>
#include <memory>

class Spx91AudioProcessorEditor final : public juce::AudioProcessorEditor,
                                        private juce::Timer {
public:
    explicit Spx91AudioProcessorEditor(Spx91AudioProcessor& processor);
    ~Spx91AudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class EditMode {
        Parameter = 0,
        Balance,
        OutputLevel
    };

    struct StoredSlot {
        std::array<float, 5> paramNorm{};
        float balance = 0.5f;
    };

    void timerCallback() override;
    void syncUiFromProcessor(bool forceAll = false);
    void updateLcdDisplay();
    void updateDrawerVisibility();
    void stepProgram(int delta);
    void stepActiveEditValue(int direction);
    void selectProgramWithRecall(int index);
    void handleStorePressed();

    static constexpr int kPanelWidth      = 1140;
    static constexpr int kCollapsedHeight = 156;
    static constexpr int kExpandedHeight  = 338;

    Spx91AudioProcessor& processor_;
    spx91::Spx91LookAndFeel lookAndFeel_;

    // Top 1U Faceplate Displays
    spx91::TwoDigitSevenSeg programLed_;
    spx91::Spx91LcdDisplay  lcdDisplay_;
    spx91::InputLedMeter    inputMeter_;

    // Top 1U Left Input Section
    juce::Slider inputKnob_;
    juce::TextButton padButton_{"-20\ndB"};

    // Top 1U Cross Cluster 1: PARAMETER / VALUE UP-DOWN / BALANCE
    juce::TextButton paramModeBtn_{"PARAM-\nETER"};
    juce::TextButton valUpBtn_{""};
    juce::TextButton valDownBtn_{""};
    juce::TextButton balanceModeBtn_{"BALANCE"};

    // Top 1U Cross Cluster 2: STORE / MEMORY UP-DOWN / RECALL
    juce::TextButton storeBtn_{"STORE"};
    juce::TextButton memUpBtn_{""};
    juce::TextButton memDownBtn_{""};
    juce::TextButton recallBtn_{"RECALL"};

    // Top 1U Cluster 3: UTILITY / FOOT TRIGGER & BYPASS
    juce::TextButton utilityBtn_{"UTILITY"};
    juce::TextButton footTriggerBtn_{"FOOT\nTRIGGER"};
    juce::TextButton bypassBtn_{"BYPASS"};

    // Collapsible Bottom Utility Drawer Controls (hidden until UTILITY is clicked)
    std::array<juce::Slider, 5> paramKnobs_;
    std::array<juce::Label, 5>  paramNameLabels_;
    std::array<juce::Label, 5>  paramValueLabels_;

    juce::Slider balanceKnob_;
    juce::Slider outputKnob_;
    juce::Label  balanceValLabel_;
    juce::Label  outputValLabel_;

    juce::ComboBox presetCombo_;
    juce::ComboBox converterCombo_;
    juce::ComboBox inputModeCombo_;

    juce::TextButton btnSymphonic15_{"15 SYMPHONIC"};
    juce::TextButton btnNevermindBass_{"NVRMND BASS"};
    juce::TextButton btnNevermindGtr_{"NVRMND GTR"};
    juce::TextButton btnNevermindVox_{"NVRMND VOX"};

    // APVTS attachments
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inputAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> balanceAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> padAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> converterAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> inputModeAtt_;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5> paramAtts_;

    EditMode editMode_         = EditMode::Parameter;
    bool     utilityExpanded_  = false;
    int      lastProgramIndex_ = -1;
    int      focusedParamSlot_ = 0;
    float    lfoPulsePhase_    = 0.0f;
    bool     suppressComboCb_  = false;

    int storeFlashFrames_  = 0;
    int recallFlashFrames_ = 0;
    std::map<int, StoredSlot> sessionRam_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Spx91AudioProcessorEditor)
};
