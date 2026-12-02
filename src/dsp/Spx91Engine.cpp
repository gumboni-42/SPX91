#include "Spx91Engine.h"

#include <algorithm>
#include <cmath>

namespace spx91 {

namespace {

// Base delay tap ratios (in milliseconds) for Early Reflections & Gate Reverb
// Carefully non-commensurate cluster modeled after Yamaha SPX91 E/R tables
constexpr std::array<float, 18> kErBaseMs = {
    3.1f,  5.7f,  8.3f,  11.9f, 15.2f, 19.8f,
    23.6f, 28.4f, 33.1f, 38.7f, 44.5f, 51.2f,
    58.9f, 66.3f, 74.8f, 83.4f, 92.7f, 103.5f
};

constexpr std::array<float, 18> kErPan = {
    -0.85f,  0.75f, -0.45f,  0.90f, -0.70f,  0.40f,
     0.82f, -0.60f,  0.55f, -0.92f,  0.30f, -0.50f,
     0.78f, -0.80f,  0.65f, -0.35f,  0.88f, -0.72f
};

// 8-channel Hadamard FDN base prime-ish delay lengths (in ms) for YM3804 Reverbs
constexpr std::array<float, 8> kRevBaseMsHall  = {29.7f, 37.1f, 43.3f, 51.7f, 59.3f, 67.1f, 76.9f, 89.3f};
constexpr std::array<float, 8> kRevBaseMsRoom  = {14.3f, 18.7f, 23.1f, 27.9f, 33.7f, 39.1f, 46.3f, 53.9f};
constexpr std::array<float, 8> kRevBaseMsVocal = {22.1f, 28.3f, 34.7f, 41.9f, 48.7f, 56.3f, 64.1f, 73.3f};
constexpr std::array<float, 8> kRevBaseMsPlate = {17.9f, 22.7f, 29.3f, 35.9f, 42.1f, 49.9f, 57.7f, 66.1f};

constexpr std::array<float, 4> kInDiffMsL = {4.7f, 7.9f, 11.3f, 15.7f};
constexpr std::array<float, 4> kInDiffMsR = {5.3f, 8.7f, 12.7f, 16.9f};

// Fast 8x8 normalized Walsh-Hadamard mixing matrix (orthogonal, energy-preserving)
inline void hadamard8(std::array<float, 8>& v) noexcept {
    // Stage 1
    for (int i = 0; i < 8; i += 2) {
        const float a = v[static_cast<size_t>(i)];
        const float b = v[static_cast<size_t>(i + 1)];
        v[static_cast<size_t>(i)]     = a + b;
        v[static_cast<size_t>(i + 1)] = a - b;
    }
    // Stage 2
    for (int i = 0; i < 8; i += 4) {
        for (int j = 0; j < 2; ++j) {
            const float a = v[static_cast<size_t>(i + j)];
            const float b = v[static_cast<size_t>(i + j + 2)];
            v[static_cast<size_t>(i + j)]     = a + b;
            v[static_cast<size_t>(i + j + 2)] = a - b;
        }
    }
    // Stage 3 + normalization by 1 / sqrt(8)
    constexpr float kNorm = 0.3535533905932738f;
    for (int j = 0; j < 4; ++j) {
        const float a = v[static_cast<size_t>(j)];
        const float b = v[static_cast<size_t>(j + 4)];
        v[static_cast<size_t>(j)]     = (a + b) * kNorm;
        v[static_cast<size_t>(j + 4)] = (a - b) * kNorm;
    }
}

} // namespace

//==============================================================================
void Spx91Engine::prepare(double hostSampleRate, int maxBlockSize) {
    hostFs_ = std::max(8000.0, hostSampleRate);
    maxBlock_ = std::max(32, maxBlockSize);

    quantL_.seed(0x19850901u);
    quantR_.seed(0x19850902u);

    reconfigureInternalRate(targetParams_.converterMode, true);
    reset();
}

void Spx91Engine::reconfigureInternalRate(ConverterMode mode, bool forceReset) {
    if (!forceReset && mode == activeConverter_)
        return;

    activeConverter_ = mode;
    if (mode == ConverterMode::CleanHost) {
        internalFs_ = hostFs_;
        resampleActive_ = false;
        resampleRatio_ = 1.0;
    } else {
        internalFs_ = kSpx91InternalFs; // Exact 31.25 kHz Yamaha SPX91 clock
        resampleActive_ = std::abs(hostFs_ - internalFs_) > 1.0;
        resampleRatio_ = internalFs_ / hostFs_;
    }

    // Configure host-rate analog anti-aliasing & reconstruction filters
    // SPX91 manual spec: 20 Hz - 12 kHz wet bandwidth (+0.5/-3 dB)
    const double cutoffHz = (mode == ConverterMode::Spx91_1985)
        ? std::min(12000.0, hostFs_ * 0.45)
        : std::min(12800.0, hostFs_ * 0.46);
    aaInL_.prepare(hostFs_, cutoffHz);
    aaInR_.prepare(hostFs_, cutoffHz);
    aaOutL_.prepare(hostFs_, cutoffHz);
    aaOutR_.prepare(hostFs_, cutoffHz);

    // Classic mid-80s pre-emphasis / complementary de-emphasis shelf
    const double emphDb = (mode == ConverterMode::Spx91_1985) ? 4.2 : 2.5;
    preEmphL_.setHighShelf(hostFs_, 3600.0, +emphDb, 0.72);
    preEmphR_.setHighShelf(hostFs_, 3600.0, +emphDb, 0.72);
    deEmphL_.setHighShelf(hostFs_, 3600.0, -emphDb, 0.72);
    deEmphR_.setHighShelf(hostFs_, 3600.0, -emphDb, 0.72);

    // Allocate internal-rate delay lines
    const int maxDelaySamples = static_cast<int>(internalFs_ * 1.15) + 64;
    mainDelayL_.prepare(maxDelaySamples);
    mainDelayR_.prepare(maxDelaySamples);
    fbDelay_.prepare(static_cast<int>(internalFs_ * 0.60) + 64);

    predelayL_.prepare(static_cast<int>(internalFs_ * 0.12) + 32);
    predelayR_.prepare(static_cast<int>(internalFs_ * 0.12) + 32);

    for (int i = 0; i < 4; ++i) {
        revInDiffL_[static_cast<size_t>(i)].prepare(static_cast<int>(internalFs_ * 0.03) + 32);
        revInDiffR_[static_cast<size_t>(i)].prepare(static_cast<int>(internalFs_ * 0.03) + 32);
    }
    for (int i = 0; i < 8; ++i) {
        revTankDelay_[static_cast<size_t>(i)].prepare(static_cast<int>(internalFs_ * 0.14) + 32);
    }

    pitchL_.prepare(internalFs_);
    pitchR_.prepare(internalFs_);
    pitchDelayL_.prepare(static_cast<int>(internalFs_ * 0.50) + 64);
    pitchDelayR_.prepare(static_cast<int>(internalFs_ * 0.50) + 64);

    freezeBuf_.assign(static_cast<size_t>(internalFs_ * 1.05) + 64, 0.0f);
    freezeWritePos_ = 0;
    freezeReadPos_ = 0.0;
    freezeRecording_ = false;
    freezePlaying_ = false;

    lastFilterProg_ = -1;
    updateDerivedFilterCoeffs();
}

void Spx91Engine::reset() {
    resamplePhase_ = 0.0;
    inHistL_.fill(0.0f);
    inHistR_.fill(0.0f);
    outHistL_.fill(0.0f);
    outHistR_.fill(0.0f);

    aaInL_.reset(); aaInR_.reset();
    aaOutL_.reset(); aaOutR_.reset();
    preEmphL_.reset(); preEmphR_.reset();
    deEmphL_.reset(); deEmphR_.reset();
    dcOutL_.reset(); dcOutR_.reset();

    ym3807_.reset();
    mainDelayL_.clear();
    mainDelayR_.clear();
    fbDelay_.clear();
    modFbStateL_ = 0.0f;
    modFbStateR_ = 0.0f;
    delayDampL_.reset();
    delayDampR_.reset();

    predelayL_.clear();
    predelayR_.clear();
    for (auto& ap : revInDiffL_) ap.clear();
    for (auto& ap : revInDiffR_) ap.clear();
    for (auto& d : revTankDelay_) d.clear();
    for (auto& lp : revTankDamp_) lp.reset();
    revHpfL_.reset(); revHpfR_.reset();
    revLpfL_.reset(); revLpfR_.reset();
    erLpfL_.reset(); erLpfR_.reset();

    for (auto& p : phaserL_) p.reset();
    for (auto& p : phaserR_) p.reset();
    phaserFbL_ = 0.0f;
    phaserFbR_ = 0.0f;

    pitchL_.reset();
    pitchR_.reset();
    pitchDelayL_.clear();
    pitchDelayR_.clear();
    pitchFbL_ = 0.0f;
    pitchFbR_ = 0.0f;

    std::fill(freezeBuf_.begin(), freezeBuf_.end(), 0.0f);
    freezeWritePos_ = 0;
    freezeReadPos_ = 0.0;
    freezeRecording_ = false;
    freezePlaying_ = false;
    freezeArmed_ = true;

    envFollower_ = 0.0f;
    gateGain_ = 0.0f;
    gateHoldCount_ = 0;
    compGainDb_ = 0.0f;
    trigPanPhase_ = 1.0f;
    trigPanGate_ = false;

    peqHpfL_.reset(); peqHpfR_.reset();
    peqMidL_.reset(); peqMidR_.reset();
    peqLpfL_.reset(); peqLpfR_.reset();

    lastFilterProg_ = -1;
}

void Spx91Engine::setParameters(const EngineParams& params) {
    targetParams_ = params;
    targetParams_.programIndex = std::clamp(targetParams_.programIndex, 0, kTotalPresets - 1);

    if (targetParams_.converterMode != activeConverter_) {
        reconfigureInternalRate(targetParams_.converterMode, false);
    }

    if (targetParams_.programIndex != activeProgramIndex_) {
        activeProgramIndex_ = targetParams_.programIndex;
        // Clear delay/feedback tails when switching program (just like SPX91 RECALL mute)
        mainDelayL_.clear();
        mainDelayR_.clear();
        fbDelay_.clear();
        modFbStateL_ = 0.0f;
        modFbStateR_ = 0.0f;
        phaserFbL_ = 0.0f;
        phaserFbR_ = 0.0f;
        pitchFbL_ = 0.0f;
        pitchFbR_ = 0.0f;
        for (auto& d : revTankDelay_) d.clear();
        for (auto& ap : revInDiffL_) ap.clear();
        for (auto& ap : revInDiffR_) ap.clear();
        freezeRecording_ = false;
        freezePlaying_ = false;
        lastFilterProg_ = -1;
    }

    currentParams_ = targetParams_;
    updateDerivedFilterCoeffs();
}

void Spx91Engine::updateDerivedFilterCoeffs() {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const auto alg = spec.algorithm;

    auto valAt = [&](int idx) -> float {
        return normToParamValue(spec.params[static_cast<size_t>(idx)], currentParams_.paramNorm[static_cast<size_t>(idx)]);
    };

    if (alg == AlgorithmType::ReverbHall || alg == AlgorithmType::ReverbRoom ||
        alg == AlgorithmType::ReverbVocal || alg == AlgorithmType::ReverbPlate) {
        const float hpf = valAt(3);
        const float lpf = valAt(4);
        if (lastFilterProg_ != activeProgramIndex_ || std::abs(hpf - lastHpfHz_) > 0.5f || std::abs(lpf - lastLpfHz_) > 5.0f) {
            if (hpf <= 35.0f) {
                revHpfL_.setBypass();
                revHpfR_.setBypass();
            } else {
                revHpfL_.setHighPass(internalFs_, hpf, 0.707);
                revHpfR_.setHighPass(internalFs_, hpf, 0.707);
            }
            if (lpf >= 11500.0f) {
                revLpfL_.setBypass();
                revLpfR_.setBypass();
            } else {
                revLpfL_.setLowPass(internalFs_, lpf, 0.707);
                revLpfR_.setLowPass(internalFs_, lpf, 0.707);
            }
            lastHpfHz_ = hpf;
            lastLpfHz_ = lpf;
            lastFilterProg_ = activeProgramIndex_;
        }
    } else if (alg == AlgorithmType::EarlyRef1 || alg == AlgorithmType::EarlyRef2 ||
               alg == AlgorithmType::GateReverb || alg == AlgorithmType::ReverseGate ||
               alg == AlgorithmType::ReverbAndGate) {
        const float lpf = valAt(4);
        if (lastFilterProg_ != activeProgramIndex_ || std::abs(lpf - lastLpfHz_) > 5.0f) {
            if (lpf >= 11500.0f) {
                erLpfL_.setBypass();
                erLpfR_.setBypass();
            } else {
                erLpfL_.setLowPass(internalFs_, lpf, 0.707);
                erLpfR_.setLowPass(internalFs_, lpf, 0.707);
            }
            lastLpfHz_ = lpf;
            lastFilterProg_ = activeProgramIndex_;
        }
    } else if (alg == AlgorithmType::ParametricEq) {
        const float hpf = valAt(0);
        const float midHz = valAt(1);
        const float midDb = valAt(2);
        const float midQ = valAt(3);
        const float lpf = valAt(4);
        if (lastFilterProg_ != activeProgramIndex_ || std::abs(hpf - lastHpfHz_) > 0.5f ||
            std::abs(lpf - lastLpfHz_) > 5.0f || std::abs(midHz - lastMidHz_) > 1.0f ||
            std::abs(midDb - lastMidDb_) > 0.05f || std::abs(midQ - lastMidQ_) > 0.02f) {
            if (hpf <= 35.0f) {
                peqHpfL_.setBypass();
                peqHpfR_.setBypass();
            } else {
                peqHpfL_.setHighPass(internalFs_, hpf, 0.707);
                peqHpfR_.setHighPass(internalFs_, hpf, 0.707);
            }
            peqMidL_.setPeaking(internalFs_, midHz, midQ, midDb);
            peqMidR_.setPeaking(internalFs_, midHz, midQ, midDb);
            if (lpf >= 11500.0f) {
                peqLpfL_.setBypass();
                peqLpfR_.setBypass();
            } else {
                peqLpfL_.setLowPass(internalFs_, lpf, 0.707);
                peqLpfR_.setLowPass(internalFs_, lpf, 0.707);
            }
            lastHpfHz_ = hpf;
            lastLpfHz_ = lpf;
            lastMidHz_ = midHz;
            lastMidDb_ = midDb;
            lastMidQ_ = midQ;
            lastFilterProg_ = activeProgramIndex_;
        }
    }
}

//==============================================================================
// Main Host-Rate Audio Processing Block
//==============================================================================
void Spx91Engine::processBlock(float* left, float* right, int numSamples) {
    if (numSamples <= 0 || left == nullptr || right == nullptr)
        return;

    const float padGain = currentParams_.padMinus20Db ? dbToLin(12.0f) : 1.0f;
    const float targetInGain  = dbToLin(currentParams_.inputGainDb) * padGain;
    const float targetOutGain = dbToLin(currentParams_.outputGainDb);
    const float targetBalance = std::clamp(currentParams_.balance, 0.0f, 1.0f);
    const float targetBypass  = currentParams_.bypass ? 1.0f : 0.0f;
    const bool  vintageMode   = (activeConverter_ != ConverterMode::CleanHost);
    const bool  is1985        = (activeConverter_ == ConverterMode::Spx91_1985);
    const bool  monoHardware  = (currentParams_.inputMode == InputMode::MonoSumHardware);

    const float smoothCoeff = 1.0f - std::exp(-1.0f / static_cast<float>(std::max(1.0, hostFs_ * 0.008)));

    float blockInPeak = 0.0f;
    float blockOutPeakL = 0.0f;
    float blockOutPeakR = 0.0f;
    bool  blockClip = false;

    for (int i = 0; i < numSamples; ++i) {
        smoothInGain_  += smoothCoeff * (targetInGain  - smoothInGain_);
        smoothOutGain_ += smoothCoeff * (targetOutGain - smoothOutGain_);
        smoothBalance_ += smoothCoeff * (targetBalance - smoothBalance_);
        smoothBypass_  += smoothCoeff * (targetBypass  - smoothBypass_);

        // Head-amp input stage (shared by direct analog bus and digital path)
        const float dryL = left[i] * smoothInGain_;
        const float dryR = right[i] * smoothInGain_;

        // Hardware SPX91 sums stereo to mono on its single 1/4" input jack
        float digInL = dryL;
        float digInR = dryR;
        if (monoHardware) {
            const float m = 0.5f * (dryL + dryR);
            digInL = m;
            digInR = m;
        }

        const float inAbs = std::max(std::abs(digInL), std::abs(digInR));
        if (inAbs > blockInPeak)
            blockInPeak = inAbs;
        if (inAbs >= 0.995f)
            blockClip = true;

        float wetL = 0.0f;
        float wetR = 0.0f;

        if (!vintageMode) {
            // Clean Host-Rate floating-point mode (no 31.25 kHz / 12 kHz bandwidth cap)
            tickInternal(digInL, digInR, wetL, wetR);
        } else {
            // 1) Analog 12 kHz anti-aliasing filter + Pre-emphasis shelf (pre-ADC)
            const float preL = preEmphL_.process(aaInL_.process(digInL));
            const float preR = preEmphR_.process(aaInR_.process(digInR));

            if (!resampleActive_) {
                const float adcL = quantL_.processAdc(preL, is1985);
                const float adcR = quantR_.processAdc(preR, is1985);
                float dspL = 0.0f, dspR = 0.0f;
                tickInternal(adcL, adcR, dspL, dspR);
                const float dacL = quantL_.processDac(dspL, is1985);
                const float dacR = quantR_.processDac(dspR, is1985);
                wetL = aaOutL_.process(deEmphL_.process(dacL));
                wetR = aaOutR_.process(deEmphR_.process(dacR));
            } else {
                // Shift host-rate input history for 4-point Hermite downsampling
                inHistL_[0] = inHistL_[1]; inHistL_[1] = inHistL_[2]; inHistL_[2] = inHistL_[3]; inHistL_[3] = preL;
                inHistR_[0] = inHistR_[1]; inHistR_[1] = inHistR_[2]; inHistR_[2] = inHistR_[3]; inHistR_[3] = preR;

                resamplePhase_ += resampleRatio_;
                while (resamplePhase_ >= 1.0) {
                    resamplePhase_ -= 1.0;
                    const float frac = static_cast<float>(1.0 - resamplePhase_ / std::max(1e-6, resampleRatio_));
                    const float f = std::clamp(frac, 0.0f, 1.0f);
                    const float downL = hermite4(inHistL_[0], inHistL_[1], inHistL_[2], inHistL_[3], f);
                    const float downR = hermite4(inHistR_[0], inHistR_[1], inHistR_[2], inHistR_[3], f);

                    // 16-bit Linear PCM ADC -> YM3804/YM3807 DSP -> 16-bit PCM54 DAC
                    const float adcL = quantL_.processAdc(downL, is1985);
                    const float adcR = quantR_.processAdc(downR, is1985);
                    float dspL = 0.0f, dspR = 0.0f;
                    tickInternal(adcL, adcR, dspL, dspR);
                    const float dacL = quantL_.processDac(dspL, is1985);
                    const float dacR = quantR_.processDac(dspR, is1985);

                    outHistL_[0] = outHistL_[1]; outHistL_[1] = outHistL_[2]; outHistL_[2] = outHistL_[3]; outHistL_[3] = dacL;
                    outHistR_[0] = outHistR_[1]; outHistR_[1] = outHistR_[2]; outHistR_[2] = outHistR_[3]; outHistR_[3] = dacR;
                }

                // 4-point Hermite upsampling -> Complementary De-Emphasis -> 12 kHz Reconstruction LPF
                const float upFrac = static_cast<float>(std::clamp(resamplePhase_, 0.0, 1.0));
                const float upL = hermite4(outHistL_[0], outHistL_[1], outHistL_[2], outHistL_[3], upFrac);
                const float upR = hermite4(outHistR_[0], outHistR_[1], outHistR_[2], outHistR_[3], upFrac);

                wetL = aaOutL_.process(deEmphL_.process(upL));
                wetR = aaOutR_.process(deEmphR_.process(upR));
            }
        }

        wetL = dcOutL_.process(wetL);
        wetR = dcOutR_.process(wetR);

        // Analog BALANCE mix (Direct 20Hz-20kHz + Stereo Effect 20Hz-12kHz)
        // Uses smooth studio-friendly constant-power-leaning blend
        const float dryMix = std::cos(smoothBalance_ * static_cast<float>(kPi * 0.5));
        const float wetMix = std::sin(smoothBalance_ * static_cast<float>(kPi * 0.5));
        const float mixedL = (dryL * dryMix + wetL * wetMix) * smoothOutGain_;
        const float mixedR = (dryR * dryMix + wetR * wetMix) * smoothOutGain_;

        // Clickless hardware BYPASS relay
        const float outL = mixedL * (1.0f - smoothBypass_) + left[i]  * smoothBypass_;
        const float outR = mixedR * (1.0f - smoothBypass_) + right[i] * smoothBypass_;

        left[i]  = flushDenormal(outL);
        right[i] = flushDenormal(outR);

        blockOutPeakL = std::max(blockOutPeakL, std::abs(outL));
        blockOutPeakR = std::max(blockOutPeakR, std::abs(outR));
    }

    // Update atomic meters (peak hold until UI polls)
    auto updateMax = [](std::atomic<float>& atom, float val) {
        float prev = atom.load(std::memory_order_relaxed);
        while (val > prev && !atom.compare_exchange_weak(prev, val, std::memory_order_relaxed)) {}
    };
    updateMax(meterInPeak_, blockInPeak);
    updateMax(meterOutPeakL_, blockOutPeakL);
    updateMax(meterOutPeakR_, blockOutPeakR);
    if (blockClip)
        meterClip_.store(true, std::memory_order_relaxed);
    meterLfoPhase_.store(static_cast<float>(ym3807_.phase()), std::memory_order_relaxed);
}

MeterSnapshot Spx91Engine::consumeMeters() noexcept {
    MeterSnapshot m;
    m.inputPeak   = meterInPeak_.exchange(0.0f, std::memory_order_relaxed);
    m.outputPeakL = meterOutPeakL_.exchange(0.0f, std::memory_order_relaxed);
    m.outputPeakR = meterOutPeakR_.exchange(0.0f, std::memory_order_relaxed);
    m.clip        = meterClip_.exchange(false, std::memory_order_relaxed);
    m.lfoPhase    = meterLfoPhase_.load(std::memory_order_relaxed);
    return m;
}

//==============================================================================
// Internal-Clock Sample Dispatcher (31.25 kHz or Host Fs)
//==============================================================================
void Spx91Engine::tickInternal(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    switch (spec.algorithm) {
        case AlgorithmType::Symphonic:
            tickSymphonic(inL, inR, outL, outR);
            break;
        case AlgorithmType::StereoFlangeA:
        case AlgorithmType::StereoFlangeB:
        case AlgorithmType::ChorusA:
        case AlgorithmType::ChorusB:
            tickFlangeOrChorus(inL, inR, outL, outR, spec.algorithm);
            break;
        case AlgorithmType::StereoPhasing:
            tickStereoPhasing(inL, inR, outL, outR);
            break;
        case AlgorithmType::Tremolo:
            tickTremolo(inL, inR, outL, outR);
            break;
        case AlgorithmType::ReverbHall:
        case AlgorithmType::ReverbRoom:
        case AlgorithmType::ReverbVocal:
        case AlgorithmType::ReverbPlate:
            tickReverb(inL, inR, outL, outR, spec.algorithm, false);
            break;
        case AlgorithmType::ReverbAndGate:
            tickReverb(inL, inR, outL, outR, AlgorithmType::ReverbHall, true);
            break;
        case AlgorithmType::EarlyRef1:
        case AlgorithmType::EarlyRef2:
        case AlgorithmType::GateReverb:
        case AlgorithmType::ReverseGate:
            tickEarlyRefOrGate(inL, inR, outL, outR, spec.algorithm);
            break;
        case AlgorithmType::DelayLR:
            tickDelayOrEcho(inL, inR, outL, outR, false);
            break;
        case AlgorithmType::StereoEcho:
            tickDelayOrEcho(inL, inR, outL, outR, true);
            break;
        case AlgorithmType::PitchChangeA:
        case AlgorithmType::PitchChangeB:
        case AlgorithmType::PitchChangeC:
        case AlgorithmType::PitchChangeD:
            tickPitchChange(inL, inR, outL, outR, spec.algorithm);
            break;
        case AlgorithmType::FreezeA:
            tickFreeze(inL, inR, outL, outR, false);
            break;
        case AlgorithmType::FreezeB:
            tickFreeze(inL, inR, outL, outR, true);
            break;
        case AlgorithmType::AutoPan:
            tickPan(inL, inR, outL, outR, false);
            break;
        case AlgorithmType::TriggeredPan:
            tickPan(inL, inR, outL, outR, true);
            break;
        case AlgorithmType::DelayVibrato:
            tickDelayVibrato(inL, inR, outL, outR);
            break;
        case AlgorithmType::AdrNoiseGate:
            tickAdrNoiseGate(inL, inR, outL, outR);
            break;
        case AlgorithmType::Compressor:
            tickCompressor(inL, inR, outL, outR);
            break;
        case AlgorithmType::ParametricEq:
            tickParametricEq(inL, inR, outL, outR);
            break;
    }
}

//==============================================================================
// PRESET 15: SYMPHONIC (YM3804 4-Tap Delay + YM3807 Quadrature LFO + 70/30 Matrix)
//==============================================================================
void Spx91Engine::tickSymphonic(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float modFreqHz = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float modDepthPct = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float depthNorm = modDepthPct * 0.01f;

    const bool vintageLut = (activeConverter_ != ConverterMode::CleanHost);
    ym3807_.advance(static_cast<double>(modFreqHz), internalFs_);

    // Write into internal delay buffers (mono hardware mode has inL == inR)
    mainDelayL_.push(inL);
    mainDelayR_.push(inR);

    // 4 evenly quadrature-spaced YM3807 LFO phases: 0°, 90°, 180°, 270°
    const float lfo0 = ym3807_.sineAt(0.00, vintageLut);
    const float lfo1 = ym3807_.sineAt(0.25, vintageLut);
    const float lfo2 = ym3807_.sineAt(0.50, vintageLut);
    const float lfo3 = ym3807_.sineAt(0.75, vintageLut);

    // Fixed ROM base delay taps (staggered ensemble offsets in ms)
    // Symmetric pair spacing: (t0,t2) = 10.88 ms and (t1,t3) = 10.88 ms so L & R
    // stay identically balanced even on low bass fundamentals (e.g. Nevermind bass).
    // At 100% Mod Depth: ±3.0 to ±3.25 ms (~±94 to ±102 samples @ 31.25 kHz) per tap.
    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float d0 = (5.80f  + depthNorm * 2.95f * lfo0) * msToSmp;
    const float d1 = (12.70f + depthNorm * 2.95f * lfo1) * msToSmp;
    const float d2 = (19.60f + depthNorm * 3.25f * lfo2) * msToSmp;
    const float d3 = (26.50f + depthNorm * 3.25f * lfo3) * msToSmp;

    const float t0 = mainDelayL_.readHermite(d0);
    const float t1 = mainDelayR_.readHermite(d1);
    const float t2 = mainDelayL_.readHermite(d2);
    const float t3 = mainDelayR_.readHermite(d3);

    // Pair opposite-phase quadrature voices with Yamaha's 70/30 weighting:
    // L = 70% t0 (0°) + 30% t2 (180°), R = 70% t1 (90°) + 30% t3 (270°).
    // 70/30 intra-pair weighting eliminates deep 50/50 comb nulls while keeping
    // L and R strictly symmetric (0.0 dB L/R balance on bass fundamentals),
    // and subtle negative cross-feed widens the stereo ensemble while preserving
    // a punchy, all-positive mono sum.
    const float groupL = 0.70f * t0 + 0.30f * t2;
    const float groupR = 0.70f * t1 + 0.30f * t3;

    constexpr float kMain  = 1.22f;
    constexpr float kCross = 0.12f;
    outL = kMain * groupL - kCross * groupR;
    outR = kMain * groupR - kCross * groupL;
}

//==============================================================================
// PRESETS 09-12: STEREO FLANGE A/B & CHORUS A/B
//==============================================================================
void Spx91Engine::tickFlangeOrChorus(float inL, float inR, float& outL, float& outR, AlgorithmType alg) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float modFreq   = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float modDepth  = normToParamValue(spec.params[1], currentParams_.paramNorm[1]) * 0.01f;
    const float modDelay  = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
    const float fbGain    = normToParamValue(spec.params[3], currentParams_.paramNorm[3]) * 0.0092f;

    const bool vintageLut = (activeConverter_ != ConverterMode::CleanHost);
    ym3807_.advance(static_cast<double>(modFreq), internalFs_);

    // Authentic SPX91 Slot-2 ROM LFO inter-channel phase offsets:
    // Flange A = 202.5 deg (0.5625 cycles), Flange B = 180 deg (0.50 cycles)
    // Chorus A = 120 deg (0.333 cycles), Chorus B = 180 deg + wider sweep
    double rightOffset = 0.50;
    float maxSweepMs = 3.2f;
    float fbSign = 1.0f;
    if (alg == AlgorithmType::StereoFlangeA) {
        rightOffset = 202.5 / 360.0;
        maxSweepMs = 2.6f;
    } else if (alg == AlgorithmType::StereoFlangeB) {
        rightOffset = 0.50;
        maxSweepMs = 3.0f;
        fbSign = -1.0f; // Negative resonant hollow flange
    } else if (alg == AlgorithmType::ChorusA) {
        rightOffset = 1.0 / 3.0;
        maxSweepMs = 3.4f;
    } else {
        rightOffset = 0.50;
        maxSweepMs = 4.2f;
    }

    const float lfoL = ym3807_.sineAt(0.0, vintageLut);
    const float lfoR = ym3807_.sineAt(rightOffset, vintageLut);

    mainDelayL_.push(std::clamp(inL + fbSign * fbGain * modFbStateL_, -2.0f, 2.0f));
    mainDelayR_.push(std::clamp(inR + fbSign * fbGain * modFbStateR_, -2.0f, 2.0f));

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float sweepMs = std::min(modDelay * 0.85f, maxSweepMs) * modDepth;
    const float dL = std::max(0.25f, modDelay + sweepMs * lfoL) * msToSmp;
    const float dR = std::max(0.25f, modDelay + sweepMs * lfoR) * msToSmp;

    const float tapL = mainDelayL_.readHermite(dL);
    const float tapR = mainDelayR_.readHermite(dR);

    modFbStateL_ = tapL;
    modFbStateR_ = tapR;

    if (alg == AlgorithmType::ChorusA || alg == AlgorithmType::ChorusB) {
        // Add third center tap (240 deg) for authentic SPX91 3-tap L/C/R chorus
        const float lfoC = ym3807_.sineAt(2.0 / 3.0, vintageLut);
        const float dC = std::max(0.4f, modDelay * 1.18f + sweepMs * 0.75f * lfoC) * msToSmp;
        const float tapC = 0.5f * (mainDelayL_.readHermite(dC) + mainDelayR_.readHermite(dC));
        outL = 0.72f * tapL + 0.36f * tapC + 0.22f * tapR;
        outR = 0.72f * tapR + 0.36f * tapC + 0.22f * tapL;
    } else {
        // 70/30 stereo matrix for Flange A/B
        outL = 0.82f * tapL + 0.35f * tapR;
        outR = 0.35f * tapL + 0.82f * tapR;
    }
}

//==============================================================================
// PRESET 13: STEREO PHASING (6-Stage Allpass Network)
//==============================================================================
void Spx91Engine::tickStereoPhasing(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float modFreq  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float modDepth = normToParamValue(spec.params[1], currentParams_.paramNorm[1]) * 0.01f;
    const float phaseDeg = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
    const float fbGain   = normToParamValue(spec.params[3], currentParams_.paramNorm[3]) * 0.0085f;

    ym3807_.advance(static_cast<double>(modFreq), internalFs_);
    const float lfoL = 0.5f + 0.5f * ym3807_.sineAt(0.0);
    const float lfoR = 0.5f + 0.5f * ym3807_.sineAt(static_cast<double>(phaseDeg) / 360.0);

    auto calcCoeff = [&](float lfo) -> float {
        const float fHz = 180.0f * std::pow(24.0f, lfo * modDepth);
        const float w = static_cast<float>(kPi * std::min<double>(fHz, internalFs_ * 0.42) / internalFs_);
        const float t = std::tan(w);
        return (t - 1.0f) / (t + 1.0f);
    };

    const float aL = calcCoeff(lfoL);
    const float aR = calcCoeff(lfoR);

    float yL = inL + fbGain * phaserFbL_;
    float yR = inR + fbGain * phaserFbR_;
    for (int i = 0; i < 6; ++i) {
        yL = phaserL_[static_cast<size_t>(i)].process(yL, aL);
        yR = phaserR_[static_cast<size_t>(i)].process(yR, aR);
    }
    phaserFbL_ = std::clamp(yL, -2.0f, 2.0f);
    phaserFbR_ = std::clamp(yR, -2.0f, 2.0f);

    outL = 0.5f * (inL + yL);
    outR = 0.5f * (inR + yR);
}

//==============================================================================
// PRESET 14: TREMOLO
//==============================================================================
void Spx91Engine::tickTremolo(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float modFreq  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float modDepth = normToParamValue(spec.params[1], currentParams_.paramNorm[1]) * 0.01f;
    const float phaseDeg = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);

    ym3807_.advance(static_cast<double>(modFreq), internalFs_);
    const float gL = 1.0f - modDepth * (0.5f - 0.5f * ym3807_.sineAt(0.0));
    const float gR = 1.0f - modDepth * (0.5f - 0.5f * ym3807_.sineAt(static_cast<double>(phaseDeg) / 360.0));

    outL = inL * gL;
    outR = inR * gR;
}

//==============================================================================
// PRESETS 01-04 & 20: YM3804 8-Channel Hadamard FDN Reverbs (+ optional Gate)
//==============================================================================
void Spx91Engine::tickReverb(float inL, float inR, float& outL, float& outR, AlgorithmType alg, bool applyGate) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float revTimeSec = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float highRatio  = applyGate ? 0.65f : normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float predelayMs = applyGate ? 12.0f : normToParamValue(spec.params[2], currentParams_.paramNorm[2]);

    const auto& baseMs = (alg == AlgorithmType::ReverbRoom)  ? kRevBaseMsRoom  :
                         (alg == AlgorithmType::ReverbVocal) ? kRevBaseMsVocal :
                         (alg == AlgorithmType::ReverbPlate) ? kRevBaseMsPlate : kRevBaseMsHall;

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);

    // Pre-delay + input HPF
    predelayL_.push(inL);
    predelayR_.push(inR);
    const float pdSmp = std::max(1.0f, predelayMs * msToSmp);
    float xL = predelayL_.readLinear(pdSmp);
    float xR = predelayR_.readLinear(pdSmp);

    if (!applyGate) {
        xL = revHpfL_.process(xL);
        xR = revHpfR_.process(xR);
    }

    // 4-stage cascaded allpass input diffusion
    const float diffG = (alg == AlgorithmType::ReverbPlate) ? 0.68f : 0.60f;
    for (int i = 0; i < 4; ++i) {
        xL = revInDiffL_[static_cast<size_t>(i)].process(xL, kInDiffMsL[static_cast<size_t>(i)] * msToSmp, diffG);
        xR = revInDiffR_[static_cast<size_t>(i)].process(xR, kInDiffMsR[static_cast<size_t>(i)] * msToSmp, diffG);
    }

    // Gentle internal tank modulation for lush, metallic-free YM3804 tails
    ym3807_.advance(0.65, internalFs_);
    const float modSmp = 0.45f * msToSmp;

    std::array<float, 8> tankOut{};
    const float dampCoeff = std::clamp(1.0f - highRatio * 0.85f, 0.05f, 0.90f);

    for (int ch = 0; ch < 8; ++ch) {
        const float lfo = ym3807_.sineAt(static_cast<double>(ch) * 0.125);
        const float dSmp = baseMs[static_cast<size_t>(ch)] * msToSmp + modSmp * lfo;
        const float raw = revTankDelay_[static_cast<size_t>(ch)].readLinear(dSmp);
        revTankDamp_[static_cast<size_t>(ch)].setCoeff(dampCoeff);
        const float damped = revTankDamp_[static_cast<size_t>(ch)].process(raw);

        // Compute RT60 gain g = 10^(-3 * T_delay / RT60)
        const float delaySec = baseMs[static_cast<size_t>(ch)] * 0.001f;
        const float fbG = std::clamp(std::pow(10.0f, -3.0f * delaySec / std::max(0.25f, revTimeSec)), 0.0f, 0.997f);
        tankOut[static_cast<size_t>(ch)] = damped * fbG;
    }

    // Orthogonal Hadamard feedback mixing
    std::array<float, 8> mixed = tankOut;
    hadamard8(mixed);

    for (int ch = 0; ch < 8; ++ch) {
        const float inject = ((ch & 1) == 0 ? xL : xR) * 0.35f;
        revTankDelay_[static_cast<size_t>(ch)].push(mixed[static_cast<size_t>(ch)] + inject);
    }

    // Stereo output tap sum (decorrelated opposite polarities across channels)
    float wL = 0.38f * (tankOut[0] - tankOut[2] + tankOut[4] - tankOut[6] + 0.5f * (tankOut[1] + tankOut[5]));
    float wR = 0.38f * (tankOut[1] - tankOut[3] + tankOut[5] - tankOut[7] + 0.5f * (tankOut[0] + tankOut[4]));

    if (applyGate) {
        // Preset 20: REVERB & GATE
        const float trigDb   = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
        const float holdMs   = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
        const float decayMs  = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);
        const float trigLin  = dbToLin(trigDb);
        const float envIn    = std::max(std::abs(inL), std::abs(inR));

        if (envIn >= trigLin) {
            gateHoldCount_ = static_cast<int>(holdMs * msToSmp);
            gateGain_ += (1.0f - gateGain_) * 0.25f;
        } else if (gateHoldCount_ > 0) {
            --gateHoldCount_;
            gateGain_ += (1.0f - gateGain_) * 0.25f;
        } else {
            const float relCoeff = std::exp(-1.0f / std::max(1.0f, decayMs * msToSmp));
            gateGain_ *= relCoeff;
        }
        outL = erLpfL_.process(wL * gateGain_);
        outR = erLpfR_.process(wR * gateGain_);
    } else {
        outL = revLpfL_.process(wL);
        outR = revLpfR_.process(wR);
    }
}

//==============================================================================
// PRESETS 05-06, 16-17: EARLY REFLECTIONS 1/2, GATE REVERB, REVERSE GATE
//==============================================================================
void Spx91Engine::tickEarlyRefOrGate(float inL, float inR, float& outL, float& outR, AlgorithmType alg) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const int   typeIdx  = static_cast<int>(std::lround(normToParamValue(spec.params[0], currentParams_.paramNorm[0])));
    const float roomSize = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float liveness = normToParamValue(spec.params[2], currentParams_.paramNorm[2]) * 0.1f; // 0..1
    const float delayMs  = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);

    const float mono = 0.5f * (inL + inR);
    mainDelayL_.push(mono);

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float sizeScale = std::clamp(0.35f + roomSize * 0.45f, 0.3f, 6.5f);

    float sumL = 0.0f;
    float sumR = 0.0f;
    for (int k = 0; k < 18; ++k) {
        const float normPos = static_cast<float>(k) / 17.0f;
        const float tapMs = delayMs + kErBaseMs[static_cast<size_t>(k)] * sizeScale;
        const float tapSmp = std::min(tapMs * msToSmp, static_cast<float>(internalFs_ * 1.05));
        const float s = mainDelayL_.readLinear(tapSmp);

        float env = 1.0f;
        if (alg == AlgorithmType::ReverseGate || ((alg == AlgorithmType::EarlyRef1 || alg == AlgorithmType::EarlyRef2) && typeIdx == 2)) {
            // Rising reverse envelope!
            env = std::pow(0.15f + 0.85f * normPos, 2.2f - liveness * 1.2f);
        } else if (alg == AlgorithmType::GateReverb) {
            // Flat punchy gated burst with abrupt cutoff
            env = 0.65f + 0.35f * liveness - 0.25f * normPos;
        } else if (typeIdx == 1) {
            // RANDOM
            env = (0.5f + 0.5f * std::sin(static_cast<float>(k) * 2.3f)) * std::pow(1.0f - normPos * 0.65f, 1.5f - liveness);
        } else if (typeIdx == 3) {
            // PLATE (dense bright decay)
            env = std::pow(1.0f - normPos * 0.55f, 1.2f - liveness * 0.8f);
        } else {
            // HALL
            env = std::pow(1.0f - normPos * 0.82f, 2.0f - liveness * 1.3f);
        }

        const float polarity = ((k % 3) == 0) ? -1.0f : 1.0f;
        const float pan = kErPan[static_cast<size_t>(k)] * ((typeIdx == 1 && alg == AlgorithmType::GateReverb) ? -1.0f : 1.0f);
        const float gL = 0.5f * (1.0f - pan);
        const float gR = 0.5f * (1.0f + pan);

        sumL += s * env * polarity * gL;
        sumR += s * env * polarity * gR;
    }

    constexpr float kNorm = 0.34f;
    outL = erLpfL_.process(sumL * kNorm);
    outR = erLpfR_.process(sumR * kNorm);
}

//==============================================================================
// PRESETS 07-08: DELAY L, R & STEREO ECHO
//==============================================================================
void Spx91Engine::tickDelayOrEcho(float inL, float inR, float& outL, float& outR, bool isEcho) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float msToSmp = static_cast<float>(internalFs_ * 0.001);

    const float delayLMs = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float delayRMs = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float high     = normToParamValue(spec.params[4], currentParams_.paramNorm[4]);

    const float damp = std::clamp(1.0f - high * 0.90f, 0.02f, 0.92f);
    delayDampL_.setCoeff(damp);
    delayDampR_.setCoeff(damp);

    if (!isEcho) {
        const float fbDelayMs = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
        const float fbGain    = normToParamValue(spec.params[3], currentParams_.paramNorm[3]) * 0.0095f;

        const float fbTap = delayDampL_.process(fbDelay_.readLinear(fbDelayMs * msToSmp));
        const float monoIn = 0.5f * (inL + inR) + fbTap * fbGain;
        mainDelayL_.push(monoIn);
        fbDelay_.push(monoIn);

        outL = mainDelayL_.readLinear(delayLMs * msToSmp);
        outR = mainDelayL_.readLinear(delayRMs * msToSmp);
    } else {
        const float fbL = normToParamValue(spec.params[2], currentParams_.paramNorm[2]) * 0.0095f;
        const float fbR = normToParamValue(spec.params[3], currentParams_.paramNorm[3]) * 0.0095f;

        const float tapL = delayDampL_.process(mainDelayL_.readLinear(delayLMs * msToSmp));
        const float tapR = delayDampR_.process(mainDelayR_.readLinear(delayRMs * msToSmp));

        mainDelayL_.push(inL + tapR * fbL);
        mainDelayR_.push(inR + tapL * fbR);

        outL = tapL;
        outR = tapR;
    }
}

//==============================================================================
// PRESETS 21-24: PITCH CHANGE A, B, C, D
//==============================================================================
void Spx91Engine::tickPitchChange(float inL, float inR, float& outL, float& outR, AlgorithmType alg) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float msToSmp = static_cast<float>(internalFs_ * 0.001);

    if (alg == AlgorithmType::PitchChangeA || alg == AlgorithmType::PitchChangeD) {
        const float semis  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
        const float cents  = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
        const float dlyMs  = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
        const float fbGain = normToParamValue(spec.params[3], currentParams_.paramNorm[3]) * 0.0090f;

        const float mono = 0.5f * (inL + inR);
        pitchDelayL_.push(std::clamp(mono + fbGain * pitchFbL_, -2.0f, 2.0f));
        const float delayed = pitchDelayL_.readLinear(std::max(1.0f, dlyMs * msToSmp));
        const float shifted = pitchL_.process(delayed, semis, cents);
        pitchFbL_ = shifted;

        // Slight stereo width for Pitch D arpeggio
        if (alg == AlgorithmType::PitchChangeD) {
            pitchDelayR_.push(shifted);
            outL = shifted;
            outR = pitchDelayR_.readLinear(std::max(1.0f, 11.0f * msToSmp));
        } else {
            outL = shifted;
            outR = shifted;
        }
    } else if (alg == AlgorithmType::PitchChangeB) {
        // Classic SPX91 Dual Stereo Micro-Pitch Detuner!
        const float semiL  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
        const float fineL  = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
        const float semiR  = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
        const float fineR  = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);
        const float dlyMs  = normToParamValue(spec.params[4], currentParams_.paramNorm[4]);

        pitchDelayL_.push(inL);
        pitchDelayR_.push(inR);
        const float delL = pitchDelayL_.readLinear(std::max(1.0f, dlyMs * msToSmp));
        const float delR = pitchDelayR_.readLinear(std::max(1.0f, (dlyMs * 1.35f) * msToSmp));

        outL = pitchL_.process(delL, semiL, fineL);
        outR = pitchR_.process(delR, semiR, fineR);
    } else {
        // Pitch Change C: Stereo fine detune + independent L/R delays + feedback
        const float fineL  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
        const float fineR  = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
        const float dlyL   = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
        const float dlyR   = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);
        const float fbGain = normToParamValue(spec.params[4], currentParams_.paramNorm[4]) * 0.0085f;

        pitchDelayL_.push(std::clamp(inL + fbGain * pitchFbL_, -2.0f, 2.0f));
        pitchDelayR_.push(std::clamp(inR + fbGain * pitchFbR_, -2.0f, 2.0f));
        const float delL = pitchDelayL_.readLinear(std::max(1.0f, dlyL * msToSmp));
        const float delR = pitchDelayR_.readLinear(std::max(1.0f, dlyR * msToSmp));

        outL = pitchL_.process(delL, 0.0f, fineL);
        outR = pitchR_.process(delR, 0.0f, fineR);
        pitchFbL_ = outL;
        pitchFbR_ = outR;
    }
}

//==============================================================================
// PRESETS 25-26: FREEZE A & B (1-Second 31.25 kHz Sampler/Looper)
//==============================================================================
void Spx91Engine::tickFreeze(float inL, float inR, float& outL, float& outR, bool loopMode) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float lenMs   = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float pitchSt = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float trigDb  = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);

    const float mono = 0.5f * (inL + inR);
    const int maxLen = std::max(64, static_cast<int>(freezeBuf_.size()) - 4);
    const int targetLen = std::clamp(static_cast<int>(lenMs * internalFs_ * 0.001), 64, maxLen);

    const bool manualEdge = currentParams_.manualTrigger && !prevManualTrigger_;
    prevManualTrigger_ = currentParams_.manualTrigger;

    const float trigLin = dbToLin(trigDb);
    if (manualEdge || (freezeArmed_ && std::abs(mono) >= trigLin && !freezeRecording_)) {
        freezeRecording_ = true;
        freezePlaying_ = false;
        freezeArmed_ = false;
        freezeWritePos_ = 0;
        freezeLength_ = targetLen;
    }
    if (std::abs(mono) < trigLin * 0.35f && !freezeRecording_ && !loopMode) {
        freezeArmed_ = true;
    }

    if (freezeRecording_) {
        freezeBuf_[static_cast<size_t>(freezeWritePos_)] = mono;
        ++freezeWritePos_;
        if (freezeWritePos_ >= freezeLength_) {
            freezeRecording_ = false;
            freezePlaying_ = true;
            freezeReadPos_ = 0.0;
        }
        outL = mono;
        outR = mono;
        return;
    }

    if (freezePlaying_ && freezeLength_ > 16) {
        const double ratio = std::pow(2.0, static_cast<double>(pitchSt) / 12.0);
        const int idx = static_cast<int>(freezeReadPos_);
        const float frac = static_cast<float>(freezeReadPos_ - static_cast<double>(idx));
        const int nextIdx = (idx + 1) % freezeLength_;
        float sample = freezeBuf_[static_cast<size_t>(idx)] +
                       frac * (freezeBuf_[static_cast<size_t>(nextIdx)] - freezeBuf_[static_cast<size_t>(idx)]);

        // Short edge crossfade to prevent loop clicks
        const int edge = std::min(64, freezeLength_ / 8);
        if (idx < edge)
            sample *= static_cast<float>(idx) / static_cast<float>(edge);
        else if (idx > freezeLength_ - edge)
            sample *= static_cast<float>(freezeLength_ - idx) / static_cast<float>(edge);

        freezeReadPos_ += ratio;
        if (freezeReadPos_ >= static_cast<double>(freezeLength_)) {
            if (loopMode)
                freezeReadPos_ -= static_cast<double>(freezeLength_);
            else
                freezePlaying_ = false;
        }
        outL = sample;
        outR = sample;
    } else {
        outL = 0.0f;
        outR = 0.0f;
    }
}

//==============================================================================
// PRESETS 27-28: AUTO PAN & TRIGGERED PAN
//==============================================================================
void Spx91Engine::tickPan(float inL, float inR, float& outL, float& outR, bool triggered) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float mono = 0.5f * (inL + inR);
    float panPos = 0.5f; // 0 = L, 1 = R

    if (!triggered) {
        const float freq  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
        const float depth = normToParamValue(spec.params[1], currentParams_.paramNorm[1]) * 0.01f;
        const int   dir   = static_cast<int>(std::lround(normToParamValue(spec.params[2], currentParams_.paramNorm[2])));

        ym3807_.advance(static_cast<double>(freq), internalFs_);
        float mod = 0.0f;
        if (dir == 0)      mod = static_cast<float>(ym3807_.phase() * 2.0 - 1.0); // L->R
        else if (dir == 1) mod = static_cast<float>(1.0 - ym3807_.phase() * 2.0); // R->L
        else               mod = ym3807_.sineAt(0.0);                             // L<->R / TURN
        panPos = 0.5f + 0.5f * depth * mod;
    } else {
        const float panTimeMs = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
        const float trigDb    = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
        const int   dir       = static_cast<int>(std::lround(normToParamValue(spec.params[2], currentParams_.paramNorm[2])));

        const bool manualEdge = currentParams_.manualTrigger && !prevManualTrigger_;
        prevManualTrigger_ = currentParams_.manualTrigger;
        const float trigLin = dbToLin(trigDb);

        if (manualEdge || (!trigPanGate_ && std::abs(mono) >= trigLin)) {
            trigPanPhase_ = 0.0f;
            trigPanGate_ = true;
        } else if (std::abs(mono) < trigLin * 0.4f) {
            trigPanGate_ = false;
        }

        const float step = 1.0f / std::max(1.0f, panTimeMs * static_cast<float>(internalFs_ * 0.001));
        trigPanPhase_ = std::min(1.0f, trigPanPhase_ + step);

        if (dir == 0)      panPos = trigPanPhase_;
        else if (dir == 1) panPos = 1.0f - trigPanPhase_;
        else               panPos = 0.5f - 0.5f * std::cos(trigPanPhase_ * static_cast<float>(kTwoPi));
    }

    const float angle = std::clamp(panPos, 0.0f, 1.0f) * static_cast<float>(kPi * 0.5);
    outL = mono * std::cos(angle) * 1.41421356f;
    outR = mono * std::sin(angle) * 1.41421356f;
}

//==============================================================================
// PRESET 29: DELAY VIBRATO
//==============================================================================
void Spx91Engine::tickDelayVibrato(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float freq   = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float depth  = normToParamValue(spec.params[1], currentParams_.paramNorm[1]) * 0.01f;
    const float baseMs = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);

    ym3807_.advance(static_cast<double>(freq), internalFs_);
    mainDelayL_.push(inL);
    mainDelayR_.push(inR);

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float sweepMs = std::min(baseMs * 0.7f, 4.0f) * depth;
    const float dL = std::max(0.5f, baseMs + sweepMs * ym3807_.sineAt(0.0)) * msToSmp;
    const float dR = std::max(0.5f, baseMs + sweepMs * ym3807_.sineAt(0.25)) * msToSmp;

    outL = mainDelayL_.readHermite(dL);
    outR = mainDelayR_.readHermite(dR);
}

//==============================================================================
// PRESET 18: ADR NOISE GATE
//==============================================================================
void Spx91Engine::tickAdrNoiseGate(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float trigDb   = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float attackMs = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float holdMs   = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
    const float decayMs  = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float envIn = std::max(std::abs(inL), std::abs(inR));
    envFollower_ = 0.992f * envFollower_ + 0.008f * envIn;

    const float trigLin = dbToLin(trigDb);
    if (envFollower_ >= trigLin) {
        gateHoldCount_ = static_cast<int>(holdMs * msToSmp);
        const float atkCoeff = 1.0f - std::exp(-1.0f / std::max(1.0f, attackMs * msToSmp));
        gateGain_ += atkCoeff * (1.0f - gateGain_);
    } else if (gateHoldCount_ > 0) {
        --gateHoldCount_;
    } else {
        const float relCoeff = std::exp(-1.0f / std::max(1.0f, decayMs * msToSmp));
        gateGain_ *= relCoeff;
    }

    outL = inL * gateGain_;
    outR = inR * gateGain_;
}

//==============================================================================
// PRESET 19: COMPRESSOR
//==============================================================================
void Spx91Engine::tickCompressor(float inL, float inR, float& outL, float& outR) {
    const auto& spec = getProgramSpec(activeProgramIndex_);
    const float threshDb  = normToParamValue(spec.params[0], currentParams_.paramNorm[0]);
    const float ratio     = normToParamValue(spec.params[1], currentParams_.paramNorm[1]);
    const float attackMs  = normToParamValue(spec.params[2], currentParams_.paramNorm[2]);
    const float releaseMs = normToParamValue(spec.params[3], currentParams_.paramNorm[3]);
    const float makeupDb  = normToParamValue(spec.params[4], currentParams_.paramNorm[4]);

    const float msToSmp = static_cast<float>(internalFs_ * 0.001);
    const float peak = std::max(std::abs(inL), std::abs(inR));
    const float inDb = 20.0f * std::log10(std::max(peak, 1.0e-6f));

    float targetRedDb = 0.0f;
    if (inDb > threshDb) {
        const float slope = (ratio >= 19.5f) ? 1.0f : (1.0f - 1.0f / std::max(1.0f, ratio));
        targetRedDb = (threshDb - inDb) * slope;
    }

    const float coeff = (targetRedDb < compGainDb_)
        ? (1.0f - std::exp(-1.0f / std::max(1.0f, attackMs * msToSmp)))
        : (1.0f - std::exp(-1.0f / std::max(1.0f, releaseMs * msToSmp)));
    compGainDb_ += coeff * (targetRedDb - compGainDb_);

    const float totalGain = dbToLin(compGainDb_ + makeupDb);
    outL = inL * totalGain;
    outR = inR * totalGain;
}

//==============================================================================
// PRESET 30: PARAMETRIC EQ
//==============================================================================
void Spx91Engine::tickParametricEq(float inL, float inR, float& outL, float& outR) {
    outL = peqLpfL_.process(peqMidL_.process(peqHpfL_.process(inL)));
    outR = peqLpfR_.process(peqMidR_.process(peqHpfR_.process(inR)));
}

} // namespace spx91
