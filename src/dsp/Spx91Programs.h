#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace spx91 {

enum class ConverterMode : int {
    Spx91_1985 = 0, // Authentic 31.25 kHz, 16-bit linear, 12 kHz LPF, pre/de-emphasis
    Spx91II_1987,   // 31.25 kHz, slightly cleaner 1987 revision (~12.8 kHz)
    CleanHost       // Full host sample rate, floating-point (no bandwidth limit)
};

enum class InputMode : int {
    MonoSumHardware = 0, // Authentic SPX91 mono input jack -> stereo output
    StereoInput          // Modern dual-channel input option
};

enum class AlgorithmType : int {
    ReverbHall = 0,
    ReverbRoom,
    ReverbVocal,
    ReverbPlate,
    EarlyRef1,
    EarlyRef2,
    DelayLR,
    StereoEcho,
    StereoFlangeA,
    StereoFlangeB,
    ChorusA,
    ChorusB,
    StereoPhasing,
    Tremolo,
    Symphonic,        // Preset 15 — The Crown Jewel
    GateReverb,
    ReverseGate,
    AdrNoiseGate,
    Compressor,
    ReverbAndGate,
    PitchChangeA,
    PitchChangeB,
    PitchChangeC,
    PitchChangeD,
    FreezeA,
    FreezeB,
    AutoPan,
    TriggeredPan,
    DelayVibrato,
    ParametricEq
};

enum class ParamFormat : int {
    Float1 = 0,     // e.g. 0.7 Hz, 2.4 s
    Float2,         // e.g. 0.15
    Integer,        // e.g. 50 %
    SignedInt,      // e.g. -9 ct, +12 st
    HpfHz,          // THRU or 32..1000 Hz
    LpfHz,          // 1.0..11.0 kHz or THRU
    ErType,         // HALL / RANDOM / REVERSE / PLATE
    GateType,       // TYPE-A / TYPE-B
    PanDir,         // L->R / R->L / L<->R / TURN
    CompRatio       // 1:1 .. INF
};

struct ParamSlotSpec {
    bool        active       = false;
    const char* name         = "---";
    const char* shortLabel   = "---";
    const char* unit         = "";
    float       minVal       = 0.0f;
    float       maxVal       = 1.0f;
    float       defaultVal   = 0.5f;
    float       skew         = 1.0f; // <1 concentrates resolution near low end
    ParamFormat format       = ParamFormat::Float1;
};

struct ProgramSpec {
    int           number;          // 1..30 (ROM), 31..36 (Nevermind / Studio RAM)
    bool          isUserPreset;
    const char*   name;            // 16-char max SPX91 LCD title
    const char*   category;        // e.g. "MOD", "REV", "E/R", "DLY", "PIT", "DYN", "EQ"
    AlgorithmType algorithm;
    float         defaultBalance;  // 0.0 (dry) .. 1.0 (wet)
    std::array<ParamSlotSpec, 5> params;
};

inline constexpr int kNumRomPresets   = 30;
inline constexpr int kNumUserPresets  = 6;
inline constexpr int kTotalPresets    = kNumRomPresets + kNumUserPresets;
inline constexpr int kDefaultPresetIndex = 14; // 0-based index -> Program 15: SYMPHONIC!

inline float normToParamValue(const ParamSlotSpec& spec, float norm) noexcept {
    norm = norm < 0.0f ? 0.0f : (norm > 1.0f ? 1.0f : norm);
    const float shaped = (spec.skew == 1.0f) ? norm : std::pow(norm, 1.0f / spec.skew);
    return spec.minVal + shaped * (spec.maxVal - spec.minVal);
}

inline float paramValueToNorm(const ParamSlotSpec& spec, float val) noexcept {
    if (spec.maxVal <= spec.minVal)
        return 0.0f;
    float t = (val - spec.minVal) / (spec.maxVal - spec.minVal);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return (spec.skew == 1.0f) ? t : std::pow(t, spec.skew);
}

inline std::string formatParamValue(const ParamSlotSpec& spec, float val) {
    if (!spec.active)
        return "---";
    char buf[32]{};
    switch (spec.format) {
        case ParamFormat::Float1:
            std::snprintf(buf, sizeof(buf), "%.1f%s", static_cast<double>(val), spec.unit);
            return buf;
        case ParamFormat::Float2:
            std::snprintf(buf, sizeof(buf), "%.2f%s", static_cast<double>(val), spec.unit);
            return buf;
        case ParamFormat::Integer:
            std::snprintf(buf, sizeof(buf), "%d%s", static_cast<int>(std::lround(val)), spec.unit);
            return buf;
        case ParamFormat::SignedInt: {
            const int iv = static_cast<int>(std::lround(val));
            if (iv > 0)
                std::snprintf(buf, sizeof(buf), "+%d%s", iv, spec.unit);
            else
                std::snprintf(buf, sizeof(buf), "%d%s", iv, spec.unit);
            return buf;
        }
        case ParamFormat::HpfHz: {
            if (val <= 35.0f)
                return "THRU";
            if (val >= 995.0f)
                return "1.0kHz";
            std::snprintf(buf, sizeof(buf), "%dHz", static_cast<int>(std::lround(val)));
            return buf;
        }
        case ParamFormat::LpfHz: {
            if (val >= 11500.0f)
                return "THRU";
            std::snprintf(buf, sizeof(buf), "%.1fkHz", static_cast<double>(val) * 0.001);
            return buf;
        }
        case ParamFormat::ErType: {
            const int idx = static_cast<int>(std::lround(val));
            static constexpr const char* kNames[] = {"HALL", "RANDOM", "REVERSE", "PLATE"};
            return kNames[(idx < 0) ? 0 : (idx > 3 ? 3 : idx)];
        }
        case ParamFormat::GateType: {
            const int idx = static_cast<int>(std::lround(val));
            return (idx == 0) ? "TYPE-A" : "TYPE-B";
        }
        case ParamFormat::PanDir: {
            const int idx = static_cast<int>(std::lround(val));
            static constexpr const char* kNames[] = {"L->R", "R->L", "L<->R", "TURN"};
            return kNames[(idx < 0) ? 0 : (idx > 3 ? 3 : idx)];
        }
        case ParamFormat::CompRatio: {
            if (val >= 19.5f)
                return "INF:1";
            std::snprintf(buf, sizeof(buf), "%.1f:1", static_cast<double>(val));
            return buf;
        }
    }
    return "---";
}

inline const std::array<ProgramSpec, kTotalPresets>& getProgramTable() {
    static const std::array<ProgramSpec, kTotalPresets> table = {{
        // 01: REV 1 HALL
        {1, false, "REV 1 HALL", "REV", AlgorithmType::ReverbHall, 0.35f, {{
            {true, "REV TIME", "REV TIME", "s",  0.3f, 99.0f, 2.4f, 0.28f, ParamFormat::Float1},
            {true, "HIGH",     "HIGH",     "",   0.1f, 1.0f,  0.6f, 1.0f,  ParamFormat::Float1},
            {true, "DELAY",    "DELAY",    "ms", 0.1f, 50.0f, 22.0f, 0.7f, ParamFormat::Float1},
            {true, "HPF",      "HPF",      "",   32.0f, 1000.0f, 32.0f, 0.45f, ParamFormat::HpfHz},
            {true, "LPF",      "LPF",      "",   1000.0f, 12000.0f, 8000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 02: REV 2 ROOM
        {2, false, "REV 2 ROOM", "REV", AlgorithmType::ReverbRoom, 0.32f, {{
            {true, "REV TIME", "REV TIME", "s",  0.3f, 99.0f, 1.2f, 0.28f, ParamFormat::Float1},
            {true, "HIGH",     "HIGH",     "",   0.1f, 1.0f,  0.7f, 1.0f,  ParamFormat::Float1},
            {true, "DELAY",    "DELAY",    "ms", 0.1f, 50.0f, 12.0f, 0.7f, ParamFormat::Float1},
            {true, "HPF",      "HPF",      "",   32.0f, 1000.0f, 60.0f, 0.45f, ParamFormat::HpfHz},
            {true, "LPF",      "LPF",      "",   1000.0f, 12000.0f, 9000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 03: REV 3 VOCAL
        {3, false, "REV 3 VOCAL", "REV", AlgorithmType::ReverbVocal, 0.30f, {{
            {true, "REV TIME", "REV TIME", "s",  0.3f, 99.0f, 2.0f, 0.28f, ParamFormat::Float1},
            {true, "HIGH",     "HIGH",     "",   0.1f, 1.0f,  0.55f, 1.0f, ParamFormat::Float1},
            {true, "DELAY",    "DELAY",    "ms", 0.1f, 50.0f, 32.0f, 0.7f, ParamFormat::Float1},
            {true, "HPF",      "HPF",      "",   32.0f, 1000.0f, 160.0f, 0.45f, ParamFormat::HpfHz},
            {true, "LPF",      "LPF",      "",   1000.0f, 12000.0f, 7500.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 04: REV 4 PLATE
        {4, false, "REV 4 PLATE", "REV", AlgorithmType::ReverbPlate, 0.34f, {{
            {true, "REV TIME", "REV TIME", "s",  0.3f, 99.0f, 1.8f, 0.28f, ParamFormat::Float1},
            {true, "HIGH",     "HIGH",     "",   0.1f, 1.0f,  0.75f, 1.0f, ParamFormat::Float1},
            {true, "DELAY",    "DELAY",    "ms", 0.1f, 50.0f, 16.0f, 0.7f, ParamFormat::Float1},
            {true, "HPF",      "HPF",      "",   32.0f, 1000.0f, 125.0f, 0.45f, ParamFormat::HpfHz},
            {true, "LPF",      "LPF",      "",   1000.0f, 12000.0f, 10000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 05: EARLY REF 1
        {5, false, "EARLY REF 1", "E/R", AlgorithmType::EarlyRef1, 0.42f, {{
            {true, "TYPE",      "TYPE",     "",   0.0f, 3.0f,  0.0f, 1.0f, ParamFormat::ErType},
            {true, "ROOM SIZE", "ROOM SZ",  "",   0.1f, 20.0f, 1.5f, 0.45f, ParamFormat::Float1},
            {true, "LIVENESS",  "LIVENESS", "",   0.0f, 10.0f, 6.0f, 1.0f,  ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 15.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 9500.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 06: EARLY REF 2
        {6, false, "EARLY REF 2", "E/R", AlgorithmType::EarlyRef2, 0.45f, {{
            {true, "TYPE",      "TYPE",     "",   0.0f, 3.0f,  1.0f, 1.0f, ParamFormat::ErType},
            {true, "ROOM SIZE", "ROOM SZ",  "",   0.1f, 20.0f, 2.2f, 0.45f, ParamFormat::Float1},
            {true, "LIVENESS",  "LIVENESS", "",   0.0f, 10.0f, 8.0f, 1.0f,  ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 24.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 8000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 07: DELAY L, R
        {7, false, "DELAY L, R", "DLY", AlgorithmType::DelayLR, 0.40f, {{
            {true, "DELAY L",   "DELAY L",  "ms", 0.1f, 500.0f, 180.0f, 0.55f, ParamFormat::Float1},
            {true, "DELAY R",   "DELAY R",  "ms", 0.1f, 500.0f, 270.0f, 0.55f, ParamFormat::Float1},
            {true, "F.B.DELAY", "FB DLY",   "ms", 0.1f, 500.0f, 270.0f, 0.55f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  35.0f,  1.0f,  ParamFormat::Integer},
            {true, "HIGH",      "HIGH",     "",   0.1f, 1.0f,   0.7f,   1.0f,  ParamFormat::Float1}
        }}},
        // 08: STEREO ECHO
        {8, false, "STEREO ECHO", "DLY", AlgorithmType::StereoEcho, 0.40f, {{
            {true, "DELAY L",   "DELAY L",  "ms", 0.1f, 500.0f, 220.0f, 0.55f, ParamFormat::Float1},
            {true, "DELAY R",   "DELAY R",  "ms", 0.1f, 500.0f, 330.0f, 0.55f, ParamFormat::Float1},
            {true, "F.B.GAIN L","FB L",     "%",  0.0f, 99.0f,  42.0f,  1.0f,  ParamFormat::Integer},
            {true, "F.B.GAIN R","FB R",     "%",  0.0f, 99.0f,  42.0f,  1.0f,  ParamFormat::Integer},
            {true, "HIGH",      "HIGH",     "",   0.1f, 1.0f,   0.65f,  1.0f,  ParamFormat::Float1}
        }}},
        // 09: STEREO FLANGE A (202.5 deg LFO offset)
        {9, false, "STEREO FLANGE A", "MOD", AlgorithmType::StereoFlangeA, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.5f, 0.35f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 65.0f, 1.0f, ParamFormat::Integer},
            {true, "MOD.DELAY", "MOD DLY",  "ms", 0.1f, 100.0f, 2.2f, 0.40f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  55.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 10: STEREO FLANGE B (180 deg inverted LFO offset)
        {10, false, "STEREO FLANGE B", "MOD", AlgorithmType::StereoFlangeB, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.8f, 0.35f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 75.0f, 1.0f, ParamFormat::Integer},
            {true, "MOD.DELAY", "MOD DLY",  "ms", 0.1f, 100.0f, 3.0f, 0.40f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  68.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 11: CHORUS A
        {11, false, "CHORUS A", "MOD", AlgorithmType::ChorusA, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.9f, 0.35f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 55.0f, 1.0f, ParamFormat::Integer},
            {true, "MOD.DELAY", "MOD DLY",  "ms", 0.1f, 100.0f, 12.0f, 0.45f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  15.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 12: CHORUS B
        {12, false, "CHORUS B", "MOD", AlgorithmType::ChorusB, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 1.4f, 0.35f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 65.0f, 1.0f, ParamFormat::Integer},
            {true, "MOD.DELAY", "MOD DLY",  "ms", 0.1f, 100.0f, 18.0f, 0.45f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  25.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 13: STEREO PHASING
        {13, false, "STEREO PHASING", "MOD", AlgorithmType::StereoPhasing, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.6f, 0.35f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 70.0f, 1.0f, ParamFormat::Integer},
            {true, "PHASE",     "PHASE",    "deg", 0.0f, 180.0f, 90.0f, 1.0f, ParamFormat::Integer},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  55.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 14: TREMOLO
        {14, false, "TREMOLO", "MOD", AlgorithmType::Tremolo, 1.00f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 4.5f, 0.45f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 75.0f, 1.0f, ParamFormat::Integer},
            {true, "PHASE",     "PHASE",    "deg", 0.0f, 180.0f, 180.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false}
        }}},
        // 15: SYMPHONIC — THE LEGENDARY PRESET 15 (Factory default: 0.7 Hz, 50%)
        {15, false, "SYMPHONIC", "MOD", AlgorithmType::Symphonic, 0.50f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.7f, 0.32f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 50.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false},
            {false}
        }}},
        // 16: GATE REVERB
        {16, false, "GATE REVERB", "GAT", AlgorithmType::GateReverb, 0.45f, {{
            {true, "TYPE",      "TYPE",     "",   0.0f, 1.0f,  0.0f, 1.0f,  ParamFormat::GateType},
            {true, "ROOM SIZE", "ROOM SZ",  "",   0.1f, 20.0f, 1.6f, 0.45f, ParamFormat::Float1},
            {true, "LIVENESS",  "LIVENESS", "",   0.0f, 10.0f, 7.0f, 1.0f,  ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 18.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 9000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 17: REVERSE GATE
        {17, false, "REVERSE GATE", "GAT", AlgorithmType::ReverseGate, 0.48f, {{
            {true, "TYPE",      "TYPE",     "",   0.0f, 1.0f,  0.0f, 1.0f,  ParamFormat::GateType},
            {true, "ROOM SIZE", "ROOM SZ",  "",   0.1f, 20.0f, 2.0f, 0.45f, ParamFormat::Float1},
            {true, "LIVENESS",  "LIVENESS", "",   0.0f, 10.0f, 8.0f, 1.0f,  ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 10.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 8500.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 18: ADR NOISE GATE
        {18, false, "ADR NOISE GATE", "DYN", AlgorithmType::AdrNoiseGate, 1.00f, {{
            {true, "TRIG LVL",  "TRIG LVL", "dB", -60.0f, 0.0f, -32.0f, 1.0f, ParamFormat::Integer},
            {true, "ATTACK",    "ATTACK",   "ms", 0.1f, 50.0f,  2.0f, 0.40f, ParamFormat::Float1},
            {true, "HOLD",      "HOLD",     "ms", 1.0f, 500.0f, 40.0f, 0.45f, ParamFormat::Float1},
            {true, "DECAY",     "DECAY",    "ms", 5.0f, 1000.0f, 180.0f, 0.45f, ParamFormat::Float1},
            {false}
        }}},
        // 19: COMPRESSOR
        {19, false, "COMPRESSOR", "DYN", AlgorithmType::Compressor, 1.00f, {{
            {true, "THRESHOLD", "THRESH",   "dB", -48.0f, 0.0f, -18.0f, 1.0f, ParamFormat::Integer},
            {true, "RATIO",     "RATIO",    "",   1.0f, 20.0f,  4.0f, 0.45f, ParamFormat::CompRatio},
            {true, "ATTACK",    "ATTACK",   "ms", 0.5f, 100.0f, 8.0f, 0.40f, ParamFormat::Float1},
            {true, "RELEASE",   "RELEASE",  "ms", 10.0f, 1000.0f, 140.0f, 0.45f, ParamFormat::Float1},
            {true, "OUT GAIN",  "MAKEUP",   "dB", -12.0f, 24.0f, 6.0f, 1.0f, ParamFormat::SignedInt}
        }}},
        // 20: REVERB & GATE
        {20, false, "REVERB & GATE", "GAT", AlgorithmType::ReverbAndGate, 0.42f, {{
            {true, "REV TIME",  "REV TIME", "s",  0.3f, 20.0f, 2.2f, 0.35f, ParamFormat::Float1},
            {true, "TRIG LVL",  "TRIG LVL", "dB", -60.0f, 0.0f, -30.0f, 1.0f, ParamFormat::Integer},
            {true, "HOLD",      "HOLD",     "ms", 10.0f, 500.0f, 180.0f, 0.45f, ParamFormat::Float1},
            {true, "DECAY",     "DECAY",    "ms", 10.0f, 500.0f, 90.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 8000.0f, 0.55f, ParamFormat::LpfHz}
        }}},
        // 21: PITCH CHANGE A (Mono Pitch + Feedback)
        {21, false, "PITCH CHANGE A", "PIT", AlgorithmType::PitchChangeA, 0.45f, {{
            {true, "PITCH",     "PITCH",    "st", -12.0f, 12.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE",      "FINE",     "ct", -100.0f, 100.0f, -12.0f, 1.0f, ParamFormat::SignedInt},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 18.0f, 0.45f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  0.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 22: PITCH CHANGE B (Dual Stereo Micro-Pitch Detune!)
        {22, false, "PITCH CHANGE B", "PIT", AlgorithmType::PitchChangeB, 0.45f, {{
            {true, "PITCH L",   "PITCH L",  "st", -12.0f, 12.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE L",    "FINE L",   "ct", -100.0f, 100.0f, -9.0f, 1.0f, ParamFormat::SignedInt},
            {true, "PITCH R",   "PITCH R",  "st", -12.0f, 12.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE R",    "FINE R",   "ct", -100.0f, 100.0f, 9.0f, 1.0f, ParamFormat::SignedInt},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 200.0f, 16.0f, 0.45f, ParamFormat::Float1}
        }}},
        // 23: PITCH CHANGE C (Stereo Detune + Individual Delays)
        {23, false, "PITCH CHANGE C", "PIT", AlgorithmType::PitchChangeC, 0.48f, {{
            {true, "FINE L",    "FINE L",   "ct", -100.0f, 100.0f, -14.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE R",    "FINE R",   "ct", -100.0f, 100.0f, 14.0f, 1.0f, ParamFormat::SignedInt},
            {true, "DELAY L",   "DELAY L",  "ms", 0.1f, 300.0f, 14.0f, 0.45f, ParamFormat::Float1},
            {true, "DELAY R",   "DELAY R",  "ms", 0.1f, 300.0f, 24.0f, 0.45f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  15.0f, 1.0f, ParamFormat::Integer}
        }}},
        // 24: PITCH CHANGE D (Harmonic Arpeggio / Feedback Shifter)
        {24, false, "PITCH CHANGE D", "PIT", AlgorithmType::PitchChangeD, 0.45f, {{
            {true, "PITCH",     "PITCH",    "st", -12.0f, 12.0f, 7.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE",      "FINE",     "ct", -100.0f, 100.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "DELAY",     "DELAY",    "ms", 1.0f, 400.0f, 140.0f, 0.50f, ParamFormat::Float1},
            {true, "F.B.GAIN",  "FB GAIN",  "%",  0.0f, 99.0f,  45.0f, 1.0f, ParamFormat::Integer},
            {false}
        }}},
        // 25: FREEZE A (1-second triggered sampler)
        {25, false, "FREEZE A", "FRZ", AlgorithmType::FreezeA, 0.65f, {{
            {true, "LENGTH",    "LENGTH",   "ms", 20.0f, 1000.0f, 450.0f, 0.55f, ParamFormat::Float1},
            {true, "PITCH",     "PITCH",    "st", -12.0f, 12.0f,  0.0f,   1.0f,  ParamFormat::SignedInt},
            {true, "TRIG LVL",  "TRIG LVL", "dB", -48.0f, 0.0f,  -20.0f,  1.0f,  ParamFormat::Integer},
            {false},
            {false}
        }}},
        // 26: FREEZE B (Looping micro-sampler)
        {26, false, "FREEZE B", "FRZ", AlgorithmType::FreezeB, 0.65f, {{
            {true, "LENGTH",    "LENGTH",   "ms", 20.0f, 1000.0f, 220.0f, 0.55f, ParamFormat::Float1},
            {true, "PITCH",     "PITCH",    "st", -12.0f, 12.0f,  0.0f,   1.0f,  ParamFormat::SignedInt},
            {true, "TRIG LVL",  "TRIG LVL", "dB", -48.0f, 0.0f,  -20.0f,  1.0f,  ParamFormat::Integer},
            {false},
            {false}
        }}},
        // 27: AUTO PAN
        {27, false, "AUTO PAN", "PAN", AlgorithmType::AutoPan, 1.00f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 1.2f, 0.40f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 85.0f, 1.0f, ParamFormat::Integer},
            {true, "DIRECTION", "DIR",      "",   0.0f, 3.0f,  2.0f, 1.0f, ParamFormat::PanDir},
            {false},
            {false}
        }}},
        // 28: TRIGGERED PAN
        {28, false, "TRIGGERED PAN", "PAN", AlgorithmType::TriggeredPan, 1.00f, {{
            {true, "PAN TIME",  "PAN TIME", "ms", 10.0f, 2000.0f, 350.0f, 0.45f, ParamFormat::Float1},
            {true, "TRIG LVL",  "TRIG LVL", "dB", -48.0f, 0.0f,  -24.0f,  1.0f,  ParamFormat::Integer},
            {true, "DIRECTION", "DIR",      "",   0.0f, 3.0f,   0.0f,    1.0f,  ParamFormat::PanDir},
            {false},
            {false}
        }}},
        // 29: DELAY VIBRATO
        {29, false, "DELAY VIBRATO", "MOD", AlgorithmType::DelayVibrato, 1.00f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 5.5f, 0.45f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 38.0f, 1.0f, ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 1.0f, 200.0f, 15.0f, 0.45f, ParamFormat::Float1},
            {false},
            {false}
        }}},
        // 30: PARAMETRIC EQ
        {30, false, "PARAMETRIC EQ", "EQ", AlgorithmType::ParametricEq, 1.00f, {{
            {true, "HPF",       "HPF",      "",   32.0f, 1000.0f, 60.0f, 0.45f, ParamFormat::HpfHz},
            {true, "MID FRQ",   "MID FRQ",  "Hz", 315.0f, 4000.0f, 1200.0f, 0.45f, ParamFormat::Integer},
            {true, "MID GAIN",  "MID GAIN", "dB", -15.0f, 15.0f, 3.0f, 1.0f, ParamFormat::SignedInt},
            {true, "MID Q",     "MID Q",    "",   0.5f, 5.0f, 1.5f, 0.55f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 12000.0f, 0.55f, ParamFormat::LpfHz}
        }}},

        // =====================================================================
        // USER RAM PRESETS (31..36): Classic Nevermind & 80s/90s Studio Settings
        // =====================================================================
        // 31: NEVERMIND BASS (Symphonic — tight slow bass width)
        {31, true, "NEVERMIND BASS", "USR", AlgorithmType::Symphonic, 0.38f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.5f, 0.32f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 42.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false},
            {false}
        }}},
        // 32: NEVERMIND GUITAR (Symphonic — shimmering wide chorus)
        {32, true, "NEVERMIND GTR", "USR", AlgorithmType::Symphonic, 0.52f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.8f, 0.32f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 68.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false},
            {false}
        }}},
        // 33: NEVERMIND VOCAL (Symphonic — Andy Wallace subtle vocal spread)
        {33, true, "NEVERMIND VOX", "USR", AlgorithmType::Symphonic, 0.26f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.6f, 0.32f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 35.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false},
            {false}
        }}},
        // 34: 80s LUSH SYMPHONIC (Zakk Wylde / synth pad huge stereo ensemble)
        {34, true, "LUSH SYMPHONIC", "USR", AlgorithmType::Symphonic, 0.58f, {{
            {true, "MOD.FREQ",  "MOD FREQ", "Hz", 0.1f, 20.0f, 0.7f, 0.32f, ParamFormat::Float1},
            {true, "MOD.DEPTH", "MOD DPTH", "%",  0.0f, 100.0f, 84.0f, 1.0f, ParamFormat::Integer},
            {false},
            {false},
            {false}
        }}},
        // 35: STUDIO MICRO PITCH (Pitch Change B: -9 / +9 cents thickener)
        {35, true, "MICRO PITCH", "USR", AlgorithmType::PitchChangeB, 0.40f, {{
            {true, "PITCH L",   "PITCH L",  "st", -12.0f, 12.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE L",    "FINE L",   "ct", -100.0f, 100.0f, -9.0f, 1.0f, ParamFormat::SignedInt},
            {true, "PITCH R",   "PITCH R",  "st", -12.0f, 12.0f, 0.0f, 1.0f, ParamFormat::SignedInt},
            {true, "FINE R",    "FINE R",   "ct", -100.0f, 100.0f, 9.0f, 1.0f, ParamFormat::SignedInt},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 200.0f, 14.0f, 0.45f, ParamFormat::Float1}
        }}},
        // 36: 80s SNARE GATE (Iconic SPX91 Gate Reverb)
        {36, true, "80S SNARE GATE", "USR", AlgorithmType::GateReverb, 0.50f, {{
            {true, "TYPE",      "TYPE",     "",   0.0f, 1.0f,  0.0f, 1.0f,  ParamFormat::GateType},
            {true, "ROOM SIZE", "ROOM SZ",  "",   0.1f, 20.0f, 1.8f, 0.45f, ParamFormat::Float1},
            {true, "LIVENESS",  "LIVENESS", "",   0.0f, 10.0f, 8.0f, 1.0f,  ParamFormat::Integer},
            {true, "DELAY",     "DELAY",    "ms", 0.1f, 400.0f, 20.0f, 0.45f, ParamFormat::Float1},
            {true, "LPF",       "LPF",      "",   1000.0f, 12000.0f, 8500.0f, 0.55f, ParamFormat::LpfHz}
        }}}
    }};
    return table;
}

inline const ProgramSpec& getProgramSpec(int index) noexcept {
    const auto& t = getProgramTable();
    if (index < 0)
        return t[0];
    if (index >= kTotalPresets)
        return t[static_cast<size_t>(kTotalPresets - 1)];
    return t[static_cast<size_t>(index)];
}

} // namespace spx91
