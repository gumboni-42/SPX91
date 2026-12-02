#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Spx91Engine.h"

namespace ParamIds {
    inline constexpr const char* program    = "program";
    inline constexpr const char* param1     = "param1";
    inline constexpr const char* param2     = "param2";
    inline constexpr const char* param3     = "param3";
    inline constexpr const char* param4     = "param4";
    inline constexpr const char* param5     = "param5";
    inline constexpr const char* balance    = "balance";
    inline constexpr const char* inputGain  = "input_gain";
    inline constexpr const char* outputGain = "output_gain";
    inline constexpr const char* padMinus20 = "pad_minus20";
    inline constexpr const char* converter  = "converter";
    inline constexpr const char* inputMode  = "input_mode";
    inline constexpr const char* bypass     = "bypass";
    inline constexpr const char* trigger    = "trigger";
}

class Spx91AudioProcessor final : public juce::AudioProcessor {
public:
    Spx91AudioProcessor();
    ~Spx91AudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SPX91"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Authentic SPX91 RECALL: selects preset & loads its factory default parameters + balance
    void recallProgramDefaults(int programIndex);

    int getActiveProgramIndex() const noexcept;
    float getParamNorm(int slot) const noexcept;
    void setParamNorm(int slot, float norm);

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    spx91::MeterSnapshot consumeMeters() noexcept { return engine_.consumeMeters(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    spx91::EngineParams readEngineParams() const;

    juce::AudioProcessorValueTreeState apvts_;
    spx91::Spx91Engine engine_;

    std::atomic<float>* pProgram_    = nullptr;
    std::array<std::atomic<float>*, 5> pSlots_ = {nullptr, nullptr, nullptr, nullptr, nullptr};
    std::atomic<float>* pBalance_    = nullptr;
    std::atomic<float>* pInputGain_  = nullptr;
    std::atomic<float>* pOutputGain_ = nullptr;
    std::atomic<float>* pPadMinus20_ = nullptr;
    std::atomic<float>* pConverter_  = nullptr;
    std::atomic<float>* pInputMode_  = nullptr;
    std::atomic<float>* pBypass_     = nullptr;
    std::atomic<float>* pTrigger_    = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Spx91AudioProcessor)
};
