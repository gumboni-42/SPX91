# SPX91 — Yamaha SPX91 & Preset 15 "SYMPHONIC" Audio Plugin

**SPX91** is a C++20 / JUCE 8 audio plugin (**AU**, **VST3**, and **Standalone**) recreating the 1985 **Yamaha SPX91 Digital Sound Processor**, with special focus on its legendary **Preset 15: SYMPHONIC** heard across Nirvana's *Nevermind* (bass, guitars, and vocals).

## Hardware & DSP Fidelity
- **True 31.25 kHz / 16-bit Linear Hardware Signal Path (`Converter` selector):**
  - **SPX91 (31.25 kHz / 12 kHz):** Resamples the wet signal to the original **31.25 kHz** internal clock with 4th-order **12 kHz** analog anti-aliasing & reconstruction filters, complementary pre/de-emphasis shelves, subtle head-amp saturation, and 16-bit linear PCM ADC/DAC quantization (~79 dB dynamic range) while keeping the direct analog dry bus full-bandwidth (`20 Hz – 20 kHz`).
  - **SPX91II (31.25 kHz '87):** Slightly cleaner 1987 revision (~12.8 kHz passband).
  - **Clean (Host Rate):** Full host sample rate floating-point mode for modern A/B comparisons.
- **Preset 15: SYMPHONIC (Startup Default):**
  - Authentic `MOD. FREQ` (`0.1 – 20.0 Hz`, factory default `0.7 Hz`) and `MOD. DEPTH` (`0 – 100%`, factory default `50%`) controls (`F.B. GAIN` and `MOD. DELAY` fixed in ROM per the Yamaha SPX91 manual).
  - **4-Tap Quadrature YM3807 LFO Ensemble:** Four staggered base delay taps modulated $90^\circ$ apart ($0^\circ, 90^\circ, 180^\circ, 270^\circ$) with $\pm 3.0\text{ ms}$ (~94 samples @ 31.25 kHz) sweep at 100% depth, routed through Yamaha's **70/30 stereo cross-feed matrix** for maximally wide stereo decorrelation that stays tight and punchy in mono.
  - **Authentic Mono-In → Stereo-Out** hardware routing (with optional Stereo-In toggle).
- **All 30 Authentic Factory ROM Presets (01–30) + 6 *Nevermind* / Studio User Presets (31–36):**
  - `01–04` Reverbs (`Hall`, `Room`, `Vocal`, `Plate`), `05–06` Early Reflections, `07–08` Delay L,R & Stereo Echo, `09–14` Stereo Flange A (202.5°) / B (180°), Chorus A/B, Stereo Phasing, Tremolo, **`15 SYMPHONIC`**, `16–20` Gate Reverb, Reverse Gate, ADR Noise Gate, Compressor, Reverb & Gate, `21–24` Pitch Change A–D, `25–26` Freeze A/B, `27–28` Auto/Triggered Pan, `29` Delay Vibrato, `30` Parametric EQ.
  - `31 NEVERMIND BASS`, `32 NEVERMIND GTR`, `33 NEVERMIND VOX`, `34 LUSH SYMPHONIC`, `35 MICRO PITCH`, `36 80S SNARE GATE`.

## Building

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Built artifacts are placed in `build/SPX91_artefacts/Release/`:
- `AU/SPX91.component`
- `VST3/SPX91.vst3`
- `Standalone/SPX91.app`

Run the headless DSP verification suite:
```bash
./build/spx91_verify
```
