#pragma once

#include "Spx91Primitives.h"
#include "Spx91Programs.h"

#include <array>
#include <atomic>
#include <vector>

namespace spx91 {

struct EngineParams {
    int           programIndex  = kDefaultPresetIndex; // Default: 14 -> Program 15 SYMPHONIC
    ConverterMode converterMode = ConverterMode::Spx91_1985;
    InputMode     inputMode     = InputMode::MonoSumHardware;

    // 5 normalized [0..1] parameter slots mapped dynamically to active program
    std::array<float, 5> paramNorm = {0.26f, 0.50f, 0.50f, 0.50f, 0.50f};

    // Front-panel hardware controls
    float inputGainDb   = 0.0f;   // -18 .. +18 dB
    bool  padMinus20Db  = false;  // +4 dBm (false) vs -20 dBm boost (+12 dB drive)
    float balance       = 0.50f;  // 0.0 (Direct) .. 1.0 (Effect)
    float outputGainDb  = 0.0f;   // -18 .. +18 dB
    bool  bypass        = false;
    bool  manualTrigger = false;  // Front-panel TRIGGER button (Freeze / Triggered Pan)
};

struct MeterSnapshot {
    float inputPeak   = 0.0f;  // Mono/max input peak into ADC (for 7-LED meter)
    float outputPeakL = 0.0f;
    float outputPeakR = 0.0f;
    bool  clip        = false;
    float lfoPhase    = 0.0f;  // For optional subtle modulation activity indicator
};

class Spx91Engine {
public:
    Spx91Engine() = default;

    void prepare(double hostSampleRate, int maxBlockSize);
    void reset();

    void setParameters(const EngineParams& params);
    void processBlock(float* left, float* right, int numSamples);

    MeterSnapshot consumeMeters() noexcept;

    double getHostSampleRate() const noexcept { return hostFs_; }
    double getInternalSampleRate() const noexcept { return internalFs_; }

private:
    void reconfigureInternalRate(ConverterMode mode, bool forceReset);
    void updateDerivedFilterCoeffs();

    // Tick one stereo sample at internal clock rate (31.25 kHz or Host Fs)
    void tickInternal(float inL, float inR, float& outL, float& outR);

    // Core algorithm processors
    void tickSymphonic(float inL, float inR, float& outL, float& outR);
    void tickFlangeOrChorus(float inL, float inR, float& outL, float& outR, AlgorithmType alg);
    void tickStereoPhasing(float inL, float inR, float& outL, float& outR);
    void tickTremolo(float inL, float inR, float& outL, float& outR);
    void tickReverb(float inL, float inR, float& outL, float& outR, AlgorithmType alg, bool applyGate);
    void tickEarlyRefOrGate(float inL, float inR, float& outL, float& outR, AlgorithmType alg);
    void tickDelayOrEcho(float inL, float inR, float& outL, float& outR, bool isEcho);
    void tickPitchChange(float inL, float inR, float& outL, float& outR, AlgorithmType alg);
    void tickFreeze(float inL, float inR, float& outL, float& outR, bool loopMode);
    void tickPan(float inL, float inR, float& outL, float& outR, bool triggered);
    void tickDelayVibrato(float inL, float inR, float& outL, float& outR);
    void tickAdrNoiseGate(float inL, float inR, float& outL, float& outR);
    void tickCompressor(float inL, float inR, float& outL, float& outR);
    void tickParametricEq(float inL, float inR, float& outL, float& outR);

    double hostFs_     = 48000.0;
    double internalFs_ = kSpx91InternalFs;
    int    maxBlock_   = 512;

    EngineParams targetParams_;
    EngineParams currentParams_;
    int           activeProgramIndex_ = kDefaultPresetIndex;
    ConverterMode activeConverter_    = ConverterMode::Spx91_1985;
    bool          prevManualTrigger_  = false;

    // Smoothed controls
    float smoothBalance_  = 0.50f;
    float smoothBypass_   = 0.0f;
    float smoothInGain_   = 1.0f;
    float smoothOutGain_  = 1.0f;

    // Resampler state (Host <-> 31.25 kHz)
    bool   resampleActive_ = true;
    double resampleRatio_  = kSpx91InternalFs / 48000.0;
    double resamplePhase_  = 0.0;
    std::array<float, 4> inHistL_  = {0, 0, 0, 0};
    std::array<float, 4> inHistR_  = {0, 0, 0, 0};
    std::array<float, 4> outHistL_ = {0, 0, 0, 0};
    std::array<float, 4> outHistR_ = {0, 0, 0, 0};

    // Analog front-end & back-end conditioning (host sample rate)
    AnalogBrickwallLPF aaInL_, aaInR_;
    AnalogBrickwallLPF aaOutL_, aaOutR_;
    Biquad preEmphL_, preEmphR_;
    Biquad deEmphL_, deEmphR_;
    Spx91Quantizer quantL_, quantR_;
    DcBlocker dcOutL_, dcOutR_;

    // YM3807 Modulation Data Generator
    Ym3807ModGenerator ym3807_;

    // Shared multi-tap delay lines (Symphonic, Flange, Chorus, Delay, Vibrato, ER, Gate)
    DelayLine mainDelayL_, mainDelayR_;
    DelayLine fbDelay_;
    float modFbStateL_ = 0.0f;
    float modFbStateR_ = 0.0f;
    OnePoleLP delayDampL_, delayDampR_;

    // Reverb YM3804 FDN engine
    DelayLine predelayL_, predelayR_;
    std::array<DelayAllpass, 4> revInDiffL_;
    std::array<DelayAllpass, 4> revInDiffR_;
    std::array<DelayLine, 8>    revTankDelay_;
    std::array<OnePoleLP, 8>    revTankDamp_;
    Biquad revHpfL_, revHpfR_;
    Biquad revLpfL_, revLpfR_;
    Biquad erLpfL_, erLpfR_;

    // Stereo Phasing (6 stages per channel)
    std::array<FirstOrderAllpass, 6> phaserL_;
    std::array<FirstOrderAllpass, 6> phaserR_;
    float phaserFbL_ = 0.0f;
    float phaserFbR_ = 0.0f;

    // Pitch Change A-D
    DualGrainPitchShifter pitchL_, pitchR_;
    DelayLine pitchDelayL_, pitchDelayR_;
    float pitchFbL_ = 0.0f;
    float pitchFbR_ = 0.0f;

    // Freeze A/B (up to 1.05 s at internalFs)
    std::vector<float> freezeBuf_;
    int   freezeWritePos_ = 0;
    int   freezeLength_   = 15625;
    double freezeReadPos_ = 0.0;
    bool  freezeRecording_ = false;
    bool  freezePlaying_   = false;
    bool  freezeArmed_     = true;

    // Dynamics (ADR Noise Gate, Compressor, Reverb & Gate, Triggered Pan)
    float envFollower_  = 0.0f;
    float gateGain_     = 0.0f;
    int   gateHoldCount_ = 0;
    float compGainDb_   = 0.0f;
    float trigPanPhase_ = 1.0f; // 1.0 = completed
    bool  trigPanGate_  = false;

    // Parametric EQ (Preset 30)
    Biquad peqHpfL_, peqHpfR_;
    Biquad peqMidL_, peqMidR_;
    Biquad peqLpfL_, peqLpfR_;

    // Cached filter params to avoid redundant biquad recomputation
    float lastHpfHz_  = -1.0f;
    float lastLpfHz_  = -1.0f;
    float lastMidHz_  = -1.0f;
    float lastMidDb_  = -999.0f;
    float lastMidQ_   = -1.0f;
    int   lastFilterProg_ = -1;

    // Lock-free UI meters
    std::atomic<float> meterInPeak_{0.0f};
    std::atomic<float> meterOutPeakL_{0.0f};
    std::atomic<float> meterOutPeakR_{0.0f};
    std::atomic<bool>  meterClip_{false};
    std::atomic<float> meterLfoPhase_{0.0f};
};

} // namespace spx91
