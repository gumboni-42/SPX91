#include "PluginProcessor.h"
#include "ui/PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr std::array<const char*, 5> kSlotParamIds = {
    ParamIds::param1, ParamIds::param2, ParamIds::param3, ParamIds::param4, ParamIds::param5
};

juce::String formatPercent(float v, int) {
    return juce::String(static_cast<int>(std::lround(v * 100.0f))) + "%";
}

juce::String formatDb(float v, int) {
    if (v > 0.05f)
        return "+" + juce::String(v, 1) + " dB";
    return juce::String(v, 1) + " dB";
}

} // namespace

//==============================================================================
Spx91AudioProcessor::Spx91AudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "SPX91_STATE", createParameterLayout())
{
    pProgram_ = apvts_.getRawParameterValue(ParamIds::program);
    for (size_t i = 0; i < 5; ++i)
        pSlots_[i] = apvts_.getRawParameterValue(kSlotParamIds[i]);
    pBalance_    = apvts_.getRawParameterValue(ParamIds::balance);
    pInputGain_  = apvts_.getRawParameterValue(ParamIds::inputGain);
    pOutputGain_ = apvts_.getRawParameterValue(ParamIds::outputGain);
    pPadMinus20_ = apvts_.getRawParameterValue(ParamIds::padMinus20);
    pConverter_  = apvts_.getRawParameterValue(ParamIds::converter);
    pInputMode_  = apvts_.getRawParameterValue(ParamIds::inputMode);
    pBypass_     = apvts_.getRawParameterValue(ParamIds::bypass);
    pTrigger_    = apvts_.getRawParameterValue(ParamIds::trigger);

    // Ensure startup defaults are exact Preset 15: SYMPHONIC (0.7 Hz, 50% depth, 50% balance)
    recallProgramDefaults(spx91::kDefaultPresetIndex);
}

juce::AudioProcessorValueTreeState::ParameterLayout Spx91AudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    juce::StringArray progNames;
    for (int i = 0; i < spx91::kTotalPresets; ++i) {
        const auto& spec = spx91::getProgramSpec(i);
        const juce::String numStr = juce::String(spec.number).paddedLeft('0', 2);
        progNames.add(numStr + " " + spec.name);
    }

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIds::program, 1},
        "Program",
        progNames,
        spx91::kDefaultPresetIndex));

    const auto& symphSpec = spx91::getProgramSpec(spx91::kDefaultPresetIndex);
    for (int i = 0; i < 5; ++i) {
        const auto& slot = symphSpec.params[static_cast<size_t>(i)];
        const float defNorm = slot.active ? spx91::paramValueToNorm(slot, slot.defaultVal) : 0.5f;
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{kSlotParamIds[static_cast<size_t>(i)], 1},
            "Parameter " + juce::String(i + 1),
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
            defNorm,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction(formatPercent)));
    }

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIds::balance, 1},
        "Balance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.005f),
        symphSpec.defaultBalance,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(formatPercent)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIds::inputGain, 1},
        "Input Level",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(formatDb)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIds::outputGain, 1},
        "Output Level",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(formatDb)));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ParamIds::padMinus20, 1},
        "Input -20dB Boost",
        false));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIds::converter, 1},
        "Converter",
        juce::StringArray{"SPX91 (31.25kHz 16-bit)", "SPX91II (31.25kHz '87)", "Clean (Host Rate)"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIds::inputMode, 1},
        "Input Routing",
        juce::StringArray{"Mono In (Hardware)", "Stereo In"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ParamIds::bypass, 1},
        "Bypass",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ParamIds::trigger, 1},
        "Trigger",
        false));

    return {params.begin(), params.end()};
}

//==============================================================================
void Spx91AudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate, samplesPerBlock);
    engine_.setParameters(readEngineParams());
}

void Spx91AudioProcessor::releaseResources() {
    engine_.reset();
}

bool Spx91AudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto outSet = layouts.getMainOutputChannelSet();
    const auto inSet  = layouts.getMainInputChannelSet();
    if (outSet != juce::AudioChannelSet::stereo())
        return false;
    return (inSet == juce::AudioChannelSet::stereo() || inSet == juce::AudioChannelSet::mono());
}

spx91::EngineParams Spx91AudioProcessor::readEngineParams() const {
    spx91::EngineParams p;
    p.programIndex  = std::clamp(static_cast<int>(std::lround(pProgram_->load())), 0, spx91::kTotalPresets - 1);
    for (size_t i = 0; i < 5; ++i)
        p.paramNorm[i] = std::clamp(pSlots_[i]->load(), 0.0f, 1.0f);
    p.balance       = std::clamp(pBalance_->load(), 0.0f, 1.0f);
    p.inputGainDb   = pInputGain_->load();
    p.outputGainDb  = pOutputGain_->load();
    p.padMinus20Db  = pPadMinus20_->load() > 0.5f;
    p.converterMode = static_cast<spx91::ConverterMode>(std::clamp(static_cast<int>(std::lround(pConverter_->load())), 0, 2));
    p.inputMode     = static_cast<spx91::InputMode>(std::clamp(static_cast<int>(std::lround(pInputMode_->load())), 0, 1));
    p.bypass        = pBypass_->load() > 0.5f;
    p.manualTrigger = pTrigger_->load() > 0.5f;
    return p;
}

void Spx91AudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear(ch, 0, numSamples);

    // If mono input on stereo output bus, duplicate mono channel into R before DSP
    if (numIn == 1 && numOut >= 2)
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

    engine_.setParameters(readEngineParams());
    if (buffer.getNumChannels() >= 2) {
        engine_.processBlock(buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);
    }
}

double Spx91AudioProcessor::getTailLengthSeconds() const {
    const auto& spec = spx91::getProgramSpec(getActiveProgramIndex());
    if (spec.algorithm == spx91::AlgorithmType::ReverbHall ||
        spec.algorithm == spx91::AlgorithmType::ReverbRoom ||
        spec.algorithm == spx91::AlgorithmType::ReverbVocal ||
        spec.algorithm == spx91::AlgorithmType::ReverbPlate)
        return 6.0;
    if (spec.algorithm == spx91::AlgorithmType::DelayLR ||
        spec.algorithm == spx91::AlgorithmType::StereoEcho)
        return 2.5;
    return 0.5;
}

//==============================================================================
void Spx91AudioProcessor::recallProgramDefaults(int programIndex) {
    programIndex = std::clamp(programIndex, 0, spx91::kTotalPresets - 1);
    const auto& spec = spx91::getProgramSpec(programIndex);

    auto setParamValue = [this](const char* id, float realVal) {
        if (auto* param = apvts_.getParameter(id)) {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(realVal));
            param->endChangeGesture();
        }
    };

    setParamValue(ParamIds::program, static_cast<float>(programIndex));
    for (int i = 0; i < 5; ++i) {
        const auto& slot = spec.params[static_cast<size_t>(i)];
        if (slot.active) {
            setParamValue(kSlotParamIds[static_cast<size_t>(i)], spx91::paramValueToNorm(slot, slot.defaultVal));
        }
    }
    setParamValue(ParamIds::balance, spec.defaultBalance);
}

int Spx91AudioProcessor::getActiveProgramIndex() const noexcept {
    if (pProgram_ == nullptr)
        return spx91::kDefaultPresetIndex;
    return std::clamp(static_cast<int>(std::lround(pProgram_->load())), 0, spx91::kTotalPresets - 1);
}

float Spx91AudioProcessor::getParamNorm(int slot) const noexcept {
    if (slot < 0 || slot >= 5 || pSlots_[static_cast<size_t>(slot)] == nullptr)
        return 0.5f;
    return std::clamp(pSlots_[static_cast<size_t>(slot)]->load(), 0.0f, 1.0f);
}

void Spx91AudioProcessor::setParamNorm(int slot, float norm) {
    if (slot < 0 || slot >= 5)
        return;
    norm = std::clamp(norm, 0.0f, 1.0f);
    if (auto* param = apvts_.getParameter(kSlotParamIds[static_cast<size_t>(slot)])) {
        param->beginChangeGesture();
        param->setValueNotifyingHost(norm);
        param->endChangeGesture();
    }
}

//==============================================================================
int Spx91AudioProcessor::getNumPrograms() {
    return spx91::kTotalPresets;
}

int Spx91AudioProcessor::getCurrentProgram() {
    return getActiveProgramIndex();
}

void Spx91AudioProcessor::setCurrentProgram(int index) {
    recallProgramDefaults(index);
}

const juce::String Spx91AudioProcessor::getProgramName(int index) {
    const auto& spec = spx91::getProgramSpec(index);
    return juce::String(spec.number).paddedLeft('0', 2) + " " + spec.name;
}

void Spx91AudioProcessor::changeProgramName(int, const juce::String&) {}

//==============================================================================
void Spx91AudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void Spx91AudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts_.state.getType())) {
        apvts_.replaceState(juce::ValueTree::fromXml(*xml));
    }
}

juce::AudioProcessorEditor* Spx91AudioProcessor::createEditor() {
    return new Spx91AudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new Spx91AudioProcessor();
}
