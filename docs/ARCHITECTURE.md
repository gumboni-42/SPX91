# Yamaha SPX91 Hardware Architecture & Preset 15 "SYMPHONIC" Technical Notes

## 1. Original 1985 Hardware Signal Path (Service Manual & Owner's Manual)

From the Yamaha SPX91 Owner's Manual & Service Manual:

- **Input Stage:** Single mono 1/4" input jack with `-20 dBm / +4 dBm` level switch, analog `INPUT LEVEL` head amplifier (HA), and 7-segment peak LED ladder (`CLIP` at digital full-scale headroom).
- **Direct (Dry) Path:** Full-bandwidth analog bypass (`20 Hz – 20 kHz`, THD `< 0.01%`), summed with the stereo wet effect outputs in the analog `BALANCE` / `OUTPUT` stage.
- **Wet (Digital) Path:**
  1. **Anti-Aliasing Filter + Pre-Emphasis:** Analog low-pass filter (`~12 kHz` -3 dB cutoff, steep rolloff toward the `15.625 kHz` Nyquist limit) paired with gentle high-frequency pre-emphasis to maximize SNR into 1985 conversion.
  2. **A/D Conversion:** Linear **16-bit PCM** at a fixed internal sampling frequency of **31.25 kHz** (`31,250 Hz`).
  3. **Core LSI DSP (`YM3804`) + Modulation Data Generator (`YM3807`):**
     - `YM3804` custom 16-bit Yamaha DSP paired with external DRAM handles delay memory, multi-tap reads, reverb feedback matrices, and pitch-change buffers.
     - `YM3807` dedicated hardware LFO / modulation generator supplies multi-phase smooth modulation waveforms for Slot-2 modulation algorithms (Flange, Chorus, Phasing, Tremolo, **Symphonic**).
  4. **D/A Conversion + Sample & Hold + Reconstruction LPF + De-Emphasis:** Multiplexed 16-bit DAC (`PCM54`-class), L/R sample-and-hold circuits, complementary de-emphasis, and 12 kHz reconstruction LPF (`20 Hz – 12 kHz` effect bandwidth, `75–81 dB` dynamic range, `< 0.03%` THD).

The contrast between the **full-range 20 Hz – 20 kHz analog dry signal** and the **dark, gluey 31.25 kHz / 12 kHz-band-limited stereo wet signal** is a defining sonic trait of the SPX91 in a dense rock mix.

---

## 2. Preset 15: SYMPHONIC — Algorithm & *Nevermind* Application

### Owner's Manual Parameters
- **Program Number:** `15` (`SYMPHONIC`)
- **Editable Parameters:**
  - `MOD. FREQ`: `0.1 – 20.0 Hz` (Factory Default: `0.7 Hz`)
  - `MOD. DEPTH`: `0 – 100%` (Factory Default: `50%`)
- **Fixed / Omitted Parameters:** Unlike `Stereo Flange`, both `F.B. GAIN` and `MOD. DELAY` are fixed in ROM to avoid metallic resonant comb-ringing.

### Internal DSP Topology
1. **Mono-to-Stereo Multi-Tap Delay Buffer (31.25 kHz):** The mono input enters a shared 31.25 kHz delay memory line read by **4 independent modulated delay taps** at staggered, non-commensurate base delays (`~6.2 ms`, `11.8 ms`, `17.5 ms`, `23.4 ms`, i.e., `~194, 369, 547, 731` samples at 31.25 kHz).
2. **Quadrature 4-Phase LFO Matrix (`YM3807`):** All four taps share the master `MOD. FREQ` clock but are offset evenly by $90^\circ$ ($0^\circ, 90^\circ, 180^\circ, 270^\circ$). At `100%` depth, each tap sweeps $\pm 3.0\text{ ms}$ ($\approx \pm 94\text{ samples}$ at 31.25 kHz; up to $\pm 3.8\text{ ms}$ on outer voices). Because two taps are always rising in pitch while two are falling, average pitch drift cancels out — yielding a massive, non-seasick ensemble wash.
3. **Yamaha 70/30 Stereo Cross-Feed Matrix:** The four quadrature taps are paired into decorrelated left/right ensemble groups and blended through the SPX91's characteristic `70/30` stereo cross-feed matrix, producing an ultra-wide pseudo-stereo image that remains punchy and non-hollow when summed to mono.

### *Nevermind* (Andy Wallace / Butch Vig) Usage Notes
- **Bass (Krist Novoselic):** Slow `MOD. FREQ` (`~0.5 Hz`), moderate `MOD. DEPTH` (`~40–45%`), `BALANCE` around `35–40%`. The 12 kHz bandwidth ceiling keeps upper harmonics smooth while quadrature pitch cancellation preserves tight low-end anchor.
- **Guitars (e.g., shimmering clean/chorused riffs):** `MOD. FREQ` (`~0.7–0.8 Hz`), deeper `MOD. DEPTH` (`~65–70%`), `BALANCE` around `50%`.
- **Vocals (subtle stereo width):** `MOD. FREQ` (`~0.6 Hz`), gentle `MOD. DEPTH` (`~35%`), subtle `BALANCE` (`~25%`).
