#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace spx91 {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kSpx91InternalFs = 31250.0; // Exact Yamaha SPX91 31.25 kHz clock

inline float flushDenormal(float x) noexcept {
    return (std::abs(x) < 1.0e-24f) ? 0.0f : x;
}

inline float dbToLin(float db) noexcept {
    return std::pow(10.0f, db * 0.05f);
}

inline float hermite4(float y0, float y1, float y2, float y3, float frac) noexcept {
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

//==============================================================================
// Power-of-two Circular Delay Line with Hermite & Linear Interpolation
//==============================================================================
class DelayLine {
public:
    void prepare(int maxSamples) {
        int sz = 64;
        while (sz < maxSamples + 16)
            sz <<= 1;
        buf_.assign(static_cast<size_t>(sz), 0.0f);
        mask_ = sz - 1;
        writePos_ = 0;
    }

    void clear() {
        std::fill(buf_.begin(), buf_.end(), 0.0f);
        writePos_ = 0;
    }

    inline void push(float x) noexcept {
        buf_[static_cast<size_t>(writePos_)] = flushDenormal(x);
        writePos_ = (writePos_ + 1) & mask_;
    }

    inline float readLinear(float delaySamples) const noexcept {
        const float clamped = std::clamp(delaySamples, 1.0f, static_cast<float>(mask_ - 4));
        const int idx = static_cast<int>(clamped);
        const float frac = clamped - static_cast<float>(idx);
        const int p0 = (writePos_ - idx) & mask_;
        const int p1 = (p0 - 1) & mask_;
        return buf_[static_cast<size_t>(p0)] + frac * (buf_[static_cast<size_t>(p1)] - buf_[static_cast<size_t>(p0)]);
    }

    inline float readHermite(float delaySamples) const noexcept {
        const float clamped = std::clamp(delaySamples, 2.0f, static_cast<float>(mask_ - 4));
        const int idx = static_cast<int>(clamped);
        const float frac = clamped - static_cast<float>(idx);
        const int p1 = (writePos_ - idx) & mask_;
        const int p0 = (p1 + 1) & mask_;
        const int p2 = (p1 - 1) & mask_;
        const int p3 = (p1 - 2) & mask_;
        return hermite4(
            buf_[static_cast<size_t>(p0)],
            buf_[static_cast<size_t>(p1)],
            buf_[static_cast<size_t>(p2)],
            buf_[static_cast<size_t>(p3)],
            frac);
    }

    inline float readInt(int delaySamples) const noexcept {
        const int d = std::clamp(delaySamples, 1, mask_ - 2);
        return buf_[static_cast<size_t>((writePos_ - d) & mask_)];
    }

private:
    std::vector<float> buf_;
    int mask_ = 63;
    int writePos_ = 0;
};

//==============================================================================
// Transposed Direct Form II Biquad Filter
//==============================================================================
class Biquad {
public:
    void reset() noexcept { z1_ = 0.0f; z2_ = 0.0f; }

    void setBypass() noexcept {
        b0_ = 1.0f; b1_ = 0.0f; b2_ = 0.0f; a1_ = 0.0f; a2_ = 0.0f;
    }

    void setLowPass(double fs, double freqHz, double q = 0.70710678) noexcept {
        freqHz = std::clamp(freqHz, 15.0, fs * 0.485);
        const double w0 = kTwoPi * freqHz / fs;
        const double c = std::cos(w0);
        const double s = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha);
        b0_ = static_cast<float>(((1.0 - c) * 0.5) * invA0);
        b1_ = static_cast<float>((1.0 - c) * invA0);
        b2_ = b0_;
        a1_ = static_cast<float>((-2.0 * c) * invA0);
        a2_ = static_cast<float>((1.0 - alpha) * invA0);
    }

    void setHighPass(double fs, double freqHz, double q = 0.70710678) noexcept {
        freqHz = std::clamp(freqHz, 15.0, fs * 0.485);
        const double w0 = kTwoPi * freqHz / fs;
        const double c = std::cos(w0);
        const double s = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha);
        b0_ = static_cast<float>(((1.0 + c) * 0.5) * invA0);
        b1_ = static_cast<float>(-(1.0 + c) * invA0);
        b2_ = b0_;
        a1_ = static_cast<float>((-2.0 * c) * invA0);
        a2_ = static_cast<float>((1.0 - alpha) * invA0);
    }

    void setPeaking(double fs, double freqHz, double q, double gainDb) noexcept {
        freqHz = std::clamp(freqHz, 20.0, fs * 0.48);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = kTwoPi * freqHz / fs;
        const double c = std::cos(w0);
        const double s = std::sin(w0);
        const double alpha = s / (2.0 * std::max(0.1, q));
        const double invA0 = 1.0 / (1.0 + alpha / A);
        b0_ = static_cast<float>((1.0 + alpha * A) * invA0);
        b1_ = static_cast<float>((-2.0 * c) * invA0);
        b2_ = static_cast<float>((1.0 - alpha * A) * invA0);
        a1_ = b1_;
        a2_ = static_cast<float>((1.0 - alpha / A) * invA0);
    }

    void setHighShelf(double fs, double freqHz, double gainDb, double slope = 0.75) noexcept {
        freqHz = std::clamp(freqHz, 100.0, fs * 0.47);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = kTwoPi * freqHz / fs;
        const double c = std::cos(w0);
        const double s = std::sin(w0);
        const double alpha = s * 0.5 * std::sqrt((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) - (A - 1.0) * c + twoSqrtAAlpha;
        const double invA0 = 1.0 / a0;
        b0_ = static_cast<float>(A * ((A + 1.0) + (A - 1.0) * c + twoSqrtAAlpha) * invA0);
        b1_ = static_cast<float>(-2.0 * A * ((A - 1.0) + (A + 1.0) * c) * invA0);
        b2_ = static_cast<float>(A * ((A + 1.0) + (A - 1.0) * c - twoSqrtAAlpha) * invA0);
        a1_ = static_cast<float>(2.0 * ((A - 1.0) - (A + 1.0) * c) * invA0);
        a2_ = static_cast<float>(((A + 1.0) - (A - 1.0) * c - twoSqrtAAlpha) * invA0);
    }

    inline float process(float x) noexcept {
        const float y = b0_ * x + z1_;
        z1_ = flushDenormal(b1_ * x - a1_ * y + z2_);
        z2_ = flushDenormal(b2_ * x - a2_ * y);
        return y;
    }

private:
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
    float z1_ = 0.0f, z2_ = 0.0f;
};

//==============================================================================
// 4th-Order Analog Anti-Aliasing & Reconstruction Filter (12 kHz SPX91 passband)
//==============================================================================
class AnalogBrickwallLPF {
public:
    void prepare(double fs, double cutoffHz) noexcept {
        // 4th-order Butterworth cascade (Q1 = 0.541196, Q2 = 1.306563)
        s1_.setLowPass(fs, cutoffHz, 0.54119610);
        s2_.setLowPass(fs, cutoffHz, 1.30656296);
    }

    void reset() noexcept {
        s1_.reset();
        s2_.reset();
    }

    inline float process(float x) noexcept {
        return s2_.process(s1_.process(x));
    }

private:
    Biquad s1_, s2_;
};

//==============================================================================
// Simple One-Pole Low-Pass / High-Pass for Reverb Damping & DC Blocking
//==============================================================================
class OnePoleLP {
public:
    void reset() noexcept { y_ = 0.0f; }
    void setCoeff(float g) noexcept { g_ = std::clamp(g, 0.0f, 0.9995f); }
    void setCutoff(double fs, double hz) noexcept {
        const double x = std::exp(-kTwoPi * std::clamp(hz, 10.0, fs * 0.49) / fs);
        g_ = static_cast<float>(x);
    }
    inline float process(float x) noexcept {
        y_ = flushDenormal((1.0f - g_) * x + g_ * y_);
        return y_;
    }

private:
    float g_ = 0.0f;
    float y_ = 0.0f;
};

class DcBlocker {
public:
    void reset() noexcept { x1_ = 0.0f; y1_ = 0.0f; }
    inline float process(float x) noexcept {
        const float y = x - x1_ + 0.9965f * y1_;
        x1_ = x;
        y1_ = flushDenormal(y);
        return y;
    }

private:
    float x1_ = 0.0f, y1_ = 0.0f;
};

//==============================================================================
// 1st-Order Allpass Stage (used in Stereo Phasing)
//==============================================================================
class FirstOrderAllpass {
public:
    void reset() noexcept { z1_ = 0.0f; }
    inline float process(float x, float a) noexcept {
        const float y = -a * x + z1_;
        z1_ = flushDenormal(x + a * y);
        return y;
    }

private:
    float z1_ = 0.0f;
};

//==============================================================================
// Schroeder / Moorer Diffuser Allpass Delay (used in YM3804 Reverbs)
//==============================================================================
class DelayAllpass {
public:
    void prepare(int maxSamples) {
        delay_.prepare(maxSamples);
    }
    void clear() { delay_.clear(); }

    inline float process(float x, float delaySamples, float g) noexcept {
        const float d = delay_.readLinear(delaySamples);
        const float v = x - g * d;
        delay_.push(v);
        return d + g * v;
    }

private:
    DelayLine delay_;
};

//==============================================================================
// Linear 16-bit PCM Quantizer with Analog Headroom Saturation & Subtle Dither
// Models the SPX91 HA -> 16-bit A/D and 16-bit PCM54 D/A stage (~78-81 dB DR)
//==============================================================================
class Spx91Quantizer {
public:
    void seed(uint32_t s) noexcept { rng_ = s ? s : 0x13579BDFu; }

    inline float nextUniform() noexcept {
        rng_ = rng_ * 1664525u + 1013904223u;
        return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f) - 0.5f;
    }

    inline float processAdc(float x, bool vintage1985) noexcept {
        // Subtle 1985 analog head-amp soft saturation near clip
        const float driven = std::tanh(x * 0.96f) / 0.96f;
        const float clamped = std::clamp(driven, -1.0f, 1.0f);
        // Linear 16-bit quantization (+ slight vintage converter floor matching ~79-83 dB DR)
        const float scale = 32768.0f;
        const float noiseAmp = vintage1985 ? 2.4f : 1.1f; // ~-79 dB vs ~-85 dB noise floor
        const float tpdf = (nextUniform() + nextUniform()) * noiseAmp;
        return std::round(clamped * scale + tpdf) / scale;
    }

    inline float processDac(float x, bool vintage1985) noexcept {
        const float clamped = std::clamp(x, -1.0f, 1.0f);
        const float scale = 32768.0f;
        // Subtle zero-crossing DAC nonlinearity characteristic of mid-80s R-2R PCM54
        const float q = std::round(clamped * scale) / scale;
        if (!vintage1985)
            return q;
        const float zc = (q >= 0.0f ? 1.0f : -1.0f) * 0.00008f;
        return std::clamp(q + zc * std::exp(-std::abs(q) * 32.0f), -1.0f, 1.0f);
    }

private:
    uint32_t rng_ = 0x2468ACE1u;
};

//==============================================================================
// Yamaha YM3807 Modulation Data Generator (Master Phase + Multi-Tap Offsets)
//==============================================================================
class Ym3807ModGenerator {
public:
    void reset() noexcept { phase_ = 0.0; }

    inline void advance(double freqHz, double sampleRate) noexcept {
        phase_ += freqHz / sampleRate;
        if (phase_ >= 1.0)
            phase_ -= std::floor(phase_);
    }

    // Returns smooth sine in [-1, +1] at master phase + phaseOffsetCycles (e.g. 0.25 = 90 deg)
    inline float sineAt(double phaseOffsetCycles, bool quantize12Bit = false) const noexcept {
        double p = phase_ + phaseOffsetCycles;
        p -= std::floor(p);
        float s = static_cast<float>(std::sin(kTwoPi * p));
        if (quantize12Bit) {
            // Subtle YM3807 11-bit/12-bit modulation LUT quantization
            s = std::round(s * 1024.0f) * (1.0f / 1024.0f);
        }
        return s;
    }

    inline float triangleAt(double phaseOffsetCycles) const noexcept {
        double p = phase_ + phaseOffsetCycles;
        p -= std::floor(p);
        return static_cast<float>(1.0 - 4.0 * std::abs(p - 0.5));
    }

    double phase() const noexcept { return phase_; }

private:
    double phase_ = 0.0;
};

//==============================================================================
// Dual-Window Hann Crossfaded Grain Pitch Shifter (for Pitch Change A-D)
//==============================================================================
class DualGrainPitchShifter {
public:
    void prepare(double fs) {
        fs_ = fs;
        // ~42 ms grain window (authentic vintage SPX91 splice character)
        windowSamples_ = static_cast<float>(std::max(128.0, fs * 0.042));
        delay_.prepare(static_cast<int>(fs * 0.15) + 64);
        reset();
    }

    void reset() {
        delay_.clear();
        phasor_ = 0.0;
    }

    inline float process(float x, float semitones, float cents) noexcept {
        delay_.push(x);
        const double totalSemis = static_cast<double>(semitones) + static_cast<double>(cents) * 0.01;
        const double ratio = std::pow(2.0, totalSemis / 12.0);
        const double step = (1.0 - ratio) / static_cast<double>(windowSamples_);
        phasor_ += step;
        if (phasor_ >= 1.0)
            phasor_ -= std::floor(phasor_);
        else if (phasor_ < 0.0)
            phasor_ += std::ceil(-phasor_);

        const double p1 = phasor_;
        double p2 = phasor_ + 0.5;
        if (p2 >= 1.0)
            p2 -= 1.0;

        // Raised-cosine (Hann) crossfade windows summing to 1.0
        const float w1 = static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * p1));
        const float w2 = static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * p2));

        const float d1 = 4.0f + static_cast<float>(p1) * windowSamples_;
        const float d2 = 4.0f + static_cast<float>(p2) * windowSamples_;
        return w1 * delay_.readHermite(d1) + w2 * delay_.readHermite(d2);
    }

private:
    double fs_ = 31250.0;
    float windowSamples_ = 1312.0f;
    double phasor_ = 0.0;
    DelayLine delay_;
};

} // namespace spx91
