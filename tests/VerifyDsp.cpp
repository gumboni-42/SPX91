#include "dsp/Spx91Engine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int gFailures = 0;

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "  [FAIL] %s\n", msg);
        ++gFailures;
    } else {
        std::printf("  [PASS] %s\n", msg);
    }
}

spx91::EngineParams makeDefaultParams(int progIdx) {
    const auto& spec = spx91::getProgramSpec(progIdx);
    spx91::EngineParams p;
    p.programIndex = progIdx;
    p.converterMode = spx91::ConverterMode::Spx91_1985;
    p.inputMode = spx91::InputMode::MonoSumHardware;
    p.balance = spec.defaultBalance;
    for (int i = 0; i < 5; ++i) {
        const auto& slot = spec.params[static_cast<size_t>(i)];
        p.paramNorm[static_cast<size_t>(i)] = slot.active ? spx91::paramValueToNorm(slot, slot.defaultVal) : 0.5f;
    }
    return p;
}

float measureSineRms(spx91::Spx91Engine& engine, double hostFs, double toneHz, int totalSamples, int settleSamples) {
    std::vector<float> bufL(static_cast<size_t>(totalSamples), 0.0f);
    std::vector<float> bufR(static_cast<size_t>(totalSamples), 0.0f);
    for (int i = 0; i < totalSamples; ++i) {
        const float s = 0.5f * static_cast<float>(std::sin(spx91::kTwoPi * toneHz * static_cast<double>(i) / hostFs));
        bufL[static_cast<size_t>(i)] = s;
        bufR[static_cast<size_t>(i)] = s;
    }

    constexpr int kBlock = 256;
    for (int pos = 0; pos < totalSamples; pos += kBlock) {
        const int n = std::min(kBlock, totalSamples - pos);
        engine.processBlock(bufL.data() + pos, bufR.data() + pos, n);
    }

    double sumSq = 0.0;
    int count = 0;
    for (int i = settleSamples; i < totalSamples; ++i) {
        sumSq += static_cast<double>(bufL[static_cast<size_t>(i)]) * bufL[static_cast<size_t>(i)];
        ++count;
    }
    return static_cast<float>(std::sqrt(sumSq / std::max(1, count)));
}

} // namespace

int main() {
    constexpr double kHostFs = 48000.0;

    std::printf("=== Yamaha SPX91 DSP Verification Suite ===\n\n");

    // -------------------------------------------------------------------------
    // TEST 1: Preset 15 SYMPHONIC — Stereo Width, Balance, & Mono Compatibility
    // -------------------------------------------------------------------------
    std::printf("[Test 1] Preset 15: SYMPHONIC (Mono Bass -> Wide Stereo Ensemble)\n");
    {
        spx91::Spx91Engine eng;
        eng.prepare(kHostFs, 256);

        auto params = makeDefaultParams(spx91::kDefaultPresetIndex); // Program 15 SYMPHONIC
        params.balance = 1.0f; // 100% wet to inspect pure Symphonic matrix
        eng.setParameters(params);

        const int total = static_cast<int>(kHostFs * 2.5); // 2.5 seconds (~1.75 LFO cycles @ 0.7 Hz)
        const int settle = static_cast<int>(kHostFs * 0.25);
        std::vector<float> L(static_cast<size_t>(total));
        std::vector<float> R(static_cast<size_t>(total));

        // Rich picked bass tone (110 Hz + harmonics, like Nevermind bass)
        for (int i = 0; i < total; ++i) {
            const double t = static_cast<double>(i) / kHostFs;
            const float s = static_cast<float>(
                0.35 * std::sin(spx91::kTwoPi * 110.0 * t) +
                0.22 * std::sin(spx91::kTwoPi * 220.0 * t) +
                0.15 * std::sin(spx91::kTwoPi * 330.0 * t) +
                0.10 * std::sin(spx91::kTwoPi * 550.0 * t) +
                0.08 * std::sin(spx91::kTwoPi * 1240.0 * t));
            L[static_cast<size_t>(i)] = s;
            R[static_cast<size_t>(i)] = s;
        }

        for (int pos = 0; pos < total; pos += 256) {
            const int n = std::min(256, total - pos);
            eng.processBlock(L.data() + pos, R.data() + pos, n);
        }

        double sumLL = 0.0, sumRR = 0.0, sumLR = 0.0, sumMono = 0.0, sumSide = 0.0;
        bool finiteOk = true;
        for (int i = settle; i < total; ++i) {
            const double l = L[static_cast<size_t>(i)];
            const double r = R[static_cast<size_t>(i)];
            if (!std::isfinite(l) || !std::isfinite(r))
                finiteOk = false;
            sumLL += l * l;
            sumRR += r * r;
            sumLR += l * r;
            const double m = 0.5 * (l + r);
            const double s = 0.5 * (l - r);
            sumMono += m * m;
            sumSide += s * s;
        }

        const int N = total - settle;
        const double rmsL = std::sqrt(sumLL / N);
        const double rmsR = std::sqrt(sumRR / N);
        const double corr = sumLR / std::max(1e-12, std::sqrt(sumLL * sumRR));
        const double sideRatio = std::sqrt(sumSide / std::max(1e-12, sumMono));
        const double lrDiffDb = 20.0 * std::log10(std::max(1e-9, rmsL) / std::max(1e-9, rmsR));

        std::printf("    RMS L = %.4f, RMS R = %.4f (diff = %+.2f dB)\n", rmsL, rmsR, lrDiffDb);
        std::printf("    L/R Correlation = %+.3f, Side/Mid Ratio = %.3f, Mono Sum RMS = %.4f\n",
                    corr, sideRatio, std::sqrt(sumMono / N));

        check(finiteOk, "All Symphonic samples finite (no NaN/Inf)");
        check(rmsL > 0.15 && rmsR > 0.15, "Symphonic wet signal has healthy unity-like level");
        check(std::abs(lrDiffDb) < 1.2, "Symphonic L/R stereo loudness balanced within 1.2 dB");
        check(corr < 0.55, "Symphonic creates strong stereo decorrelation from mono input");
        check(sideRatio > 0.45, "Symphonic produces substantial stereo side width");
        check(std::sqrt(sumMono / N) > rmsL * 0.50, "Symphonic mono sum stays punchy without hollow cancellation");
    }

    // -------------------------------------------------------------------------
    // TEST 2: Hardware 31.25 kHz / 12 kHz Wet Bandwidth vs 20 kHz Dry Bus
    // -------------------------------------------------------------------------
    std::printf("\n[Test 2] Hardware 31.25 kHz / 12 kHz Anti-Aliasing & Reconstruction Bandwidth\n");
    {
        spx91::Spx91Engine eng;
        eng.prepare(kHostFs, 256);

        // Use Preset 30 Parametric EQ flat (HPF THRU, MID 0dB, LPF THRU) to measure converter response directly
        auto flatPeq = makeDefaultParams(29); // index 29 = Program 30 PEQ
        flatPeq.paramNorm[0] = 0.0f; // HPF THRU
        flatPeq.paramNorm[2] = 0.5f; // MID 0 dB
        flatPeq.paramNorm[4] = 1.0f; // LPF THRU
        flatPeq.balance = 1.0f;      // 100% wet

        // 2a) SPX91 1985 31.25kHz mode
        flatPeq.converterMode = spx91::ConverterMode::Spx91_1985;
        eng.setParameters(flatPeq);
        eng.reset();
        const float rms1kVintage  = measureSineRms(eng, kHostFs, 1000.0, 24000, 4000);
        eng.reset();
        const float rms15kVintage = measureSineRms(eng, kHostFs, 15000.0, 24000, 4000);
        const float dropVintageDb = 20.0f * std::log10(std::max(1e-7f, rms15kVintage) / std::max(1e-7f, rms1kVintage));

        // 2b) Clean Host mode
        flatPeq.converterMode = spx91::ConverterMode::CleanHost;
        eng.setParameters(flatPeq);
        eng.reset();
        const float rms1kClean  = measureSineRms(eng, kHostFs, 1000.0, 24000, 4000);
        eng.reset();
        const float rms15kClean = measureSineRms(eng, kHostFs, 15000.0, 24000, 4000);
        const float dropCleanDb = 20.0f * std::log10(std::max(1e-7f, rms15kClean) / std::max(1e-7f, rms1kClean));

        // 2c) Analog Dry Path in SPX91_1985 mode (balance = 0%) must stay full-bandwidth 20 Hz - 20 kHz
        flatPeq.converterMode = spx91::ConverterMode::Spx91_1985;
        flatPeq.balance = 0.0f;
        eng.setParameters(flatPeq);
        eng.reset();
        const float rms15kDry = measureSineRms(eng, kHostFs, 15000.0, 12000, 2000);

        std::printf("    SPX91 1985 wet: 1kHz=%.4f, 15kHz=%.4f (attenuation = %.1f dB)\n",
                    rms1kVintage, rms15kVintage, dropVintageDb);
        std::printf("    Clean Host wet: 1kHz=%.4f, 15kHz=%.4f (delta = %+.1f dB)\n",
                    rms1kClean, rms15kClean, dropCleanDb);
        std::printf("    SPX91 1985 dry (Balance 0%%): 15kHz=%.4f (expected ~0.3536)\n", rms15kDry);

        check(dropVintageDb < -12.0f, "SPX91 31.25kHz converter rolls off 15 kHz by >12 dB (12 kHz passband)");
        check(std::abs(dropCleanDb) < 1.5f, "Clean Host mode preserves 15 kHz within 1.5 dB");
        check(rms15kDry > 0.33f, "Direct analog dry bus stays full-bandwidth 20 Hz-20 kHz");
    }

    // -------------------------------------------------------------------------
    // TEST 3: All 36 Presets (30 ROM + 6 Nevermind/Studio RAM) Stability Sweep
    // -------------------------------------------------------------------------
    std::printf("\n[Test 3] All 36 Presets Stability & Output Verification\n");
    {
        spx91::Spx91Engine eng;
        eng.prepare(kHostFs, 256);

        int allStable = 0;
        int allAudible = 0;

        for (int idx = 0; idx < spx91::kTotalPresets; ++idx) {
            auto params = makeDefaultParams(idx);
            params.balance = 0.75f;
            if (idx == 24 || idx == 25 || idx == 27)
                params.manualTrigger = true;
            eng.setParameters(params);
            eng.reset();

            constexpr int kLen = 16384;
            std::vector<float> L(kLen, 0.0f), R(kLen, 0.0f);
            for (int i = 0; i < 4096; ++i) {
                const float env = static_cast<float>(std::exp(-static_cast<double>(i) / 1400.0));
                const float sig = env * 0.5f * static_cast<float>(
                    std::sin(spx91::kTwoPi * 220.0 * i / kHostFs) +
                    0.5 * std::sin(spx91::kTwoPi * 660.0 * i / kHostFs));
                L[static_cast<size_t>(i)] = sig;
                R[static_cast<size_t>(i)] = sig;
            }

            for (int pos = 0; pos < kLen; pos += 256) {
                if (pos == 512) {
                    params.manualTrigger = false;
                    eng.setParameters(params);
                }
                eng.processBlock(L.data() + pos, R.data() + pos, 256);
            }

            float maxAbs = 0.0f;
            bool ok = true;
            for (int i = 0; i < kLen; ++i) {
                if (!std::isfinite(L[static_cast<size_t>(i)]) || !std::isfinite(R[static_cast<size_t>(i)]))
                    ok = false;
                maxAbs = std::max(maxAbs, std::max(std::abs(L[static_cast<size_t>(i)]), std::abs(R[static_cast<size_t>(i)])));
            }
            if (ok && maxAbs < 4.0f)
                ++allStable;
            if (maxAbs > 0.02f)
                ++allAudible;
        }

        std::printf("    Stable presets: %d / %d, Audible presets: %d / %d\n",
                    allStable, spx91::kTotalPresets, allAudible, spx91::kTotalPresets);
        check(allStable == spx91::kTotalPresets, "All 36 presets finite & bounded (< 4.0 peak)");
        check(allAudible == spx91::kTotalPresets, "All 36 presets produce healthy audio output");
    }

    std::printf("\n=== Summary: %s (%d failures) ===\n",
                gFailures == 0 ? "ALL PASSED" : "FAILED", gFailures);
    return gFailures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
