# AURUM Master

A professional mastering processor for **macOS (Apple Silicon + Intel)** and **Windows 10/11**, available as a
**standalone application** and a **VST3 plug-in**. Both run the *same* 64-bit DSP engine.

AURUM Master is a two-module mastering chain: a console-style **stereo bus compressor** for glue and
punch, feeding a **loudness maximizer** with a continuous Character control, a separate oversampled
**soft-clip** stage and **true-peak output protection**. All code, branding and artwork are original
implementations written from scratch. AURUM Master is not affiliated with SSL, iZotope or any other manufacturer,
contains none of their code, algorithms or presets, and makes no claim to sound identical to their products.

![Advanced view](docs/images/plugin_advanced.png)

## Signal flow

```
INPUT → INPUT GAIN → BUS COMPRESSOR → MAXIMIZER (threshold → look-ahead limiter)
      → SOFT CLIP (oversampled) → TRUE-PEAK OUTPUT PROTECTION → OUTPUT GAIN → DITHER → OUTPUT
```

Compressor, maximizer and soft clip each have their own bypass (click-free, latency-compensated).

## Features

**Bus compressor** (console bus-compressor workflow)
- Threshold, Ratio **2:1 / 4:1 / 10:1**, Attack **0.1 / 0.3 / 1 / 3 / 10 / 30 ms**,
  Release **0.1 / 0.3 / 0.6 / 1.2 s / Auto**, Makeup, Mix (dry/wet), Stereo Link, bypass
- Analog-style RC detector on the rectified signal: dB-linear gain recovery (the smooth bus "glue"), fast
  attacks that grab and add character when pushed, ratio-dependent soft knee
- Program-dependent Auto release (fast after transients, slow on sustained compression)
- Side-chain high-pass and low-pass filters, **external side-chain input in the VST3**, stereo-linked detection,
  automatic gain compensation, accurate per-channel gain-reduction metering; zero latency

**Maximizer**
- Threshold (peaks at the threshold are raised to the ceiling), Ceiling (e.g. −1.0 / −0.3 dBTP one-click),
  Character, True Peak, Input Gain, Output Gain, bypass
- **Character 0–10** continuously reshapes the limiter: attack window, knee, transient and sustained release,
  release memory and low-frequency release floor — 0 fast & aggressive, 5 balanced & punchy, 10 smooth & transparent
- 5 ms look-ahead with *guaranteed* peak control, program-dependent and frequency-aware release,
  ≥ 8x-resolution true-peak detection, stereo-linked (image cannot shift)

**Soft clip** — Amount (up to 6 dB of density at the same ceiling), Shape (smooth → firm knee), Harmonics
(odd → added even order), bypass; 8x/4x/2x linear-phase oversampling; stereo-linked.

**Metering** — input/output peak, true peak, RMS, VU, correlation, compressor/limiter/protection/clip activity,
integrated / short-term / momentary LUFS (ITU-R BS.1770-4, EBU R128), LRA, histogram, 60-second loudness graph,
selectable delivery targets with tolerance.

**Monitoring** — latency-compensated global bypass (A/B), difference, Mid/Side/Left/Right solo, constant-gain
(loudness-matched) monitoring. **Dither** — 16/24-bit TPDF with None/Flat/Normal/Ultra noise shaping, last in chain,
with automatic headroom so the dithered output still respects the ceiling.

**Standalone application** — WAV/AIFF/FLAC import and playback, audio device / interface / sample-rate selection,
A/B with loudness matching, offline export (WAV/AIFF/FLAC, 16/24/32-float, 44.1–192 kHz with high-quality SRC),
presets, undo/redo, sessions. **VST3** — stereo in/out plus optional side-chain bus, full automation, state recall,
reported latency. Both use the same engine.

## Quality evidence

The DSP core is framework-free C++17 and verified by an automated objective test-suite (`tests/DspTests.cpp`,
~200 checks on every CI build). Highlights (full numbers in [docs/MEASUREMENTS.md](docs/MEASUREMENTS.md)):

- Loudness meter: EBU Tech 3341/3342 test signals within ±0.1 LU (LRA ±1 LU) at 44.1–192 kHz
- Maximizer, every Character with and without soft clip, against an independent 16x reference: sample peaks never
  above the ceiling, true peaks within +0.05 dB for programme band-limited to 20 kHz
- Character measurably and monotonically changes loudness and distortion (e.g. 40 Hz THD+N from about −38 dB at 0
  to about −60 dB at 10); automating it causes no clicks
- Bus compressor: static curve per ratio, ordered attack/release steps, dB-linear release, program-dependent Auto
  release, stereo link, side-chain filters, external key, exact unity below the knee; clean at glue settings
  (1 kHz THD+N ≈ −87 dB), deliberately characterful at aggressive settings
- Soft clip: +2 to +4.6 LUFS of density at the same true-peak ceiling, aliasing ≤ −84 dB at full settings
- Bypasses and neutral settings null to the latency-compensated input; pan position preserved to 0.0001 dB

Objective tests can't replace listening. Formal loudness-matched listening tests have not been run yet (see
[docs/MEASUREMENTS.md](docs/MEASUREMENTS.md#listening-tests) for the suggested procedure using the built-in
Match Loudness / Constant Gain monitoring).

## Building

Requirements: CMake ≥ 3.22, a C++17 compiler (Xcode 14+, Visual Studio 2022, GCC 11+/Clang 14+), Git.
JUCE 8.0.4 is downloaded automatically.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure   # objective DSP tests
```

Universal macOS build: add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
Details, Linux dependencies and options: [docs/BUILDING.md](docs/BUILDING.md).

Every push builds macOS (universal DMG + pkg), Windows (x64 installer) and Linux with GitHub Actions; pushing a
tag `vX.Y.Z` publishes a GitHub release with the installers attached.

## Installing

See [docs/INSTALLING.md](docs/INSTALLING.md). In short: macOS — open the DMG and run the installer package;
Windows — run `AURUM-Master-x.y.z-Windows-x64-Setup.exe`.

## Documentation

- [docs/USER_GUIDE.md](docs/USER_GUIDE.md) — controls and workflow
- [docs/DSP.md](docs/DSP.md) — algorithms and signal flow
- [docs/MEASUREMENTS.md](docs/MEASUREMENTS.md) — test methodology and results
- [docs/BUILDING.md](docs/BUILDING.md), [docs/INSTALLING.md](docs/INSTALLING.md)

## Licensing note

This project uses the JUCE framework, which is dual-licensed (AGPLv3 or a commercial JUCE licence).
Distributing binaries requires either releasing this project under AGPLv3-compatible terms or holding an
appropriate JUCE licence. VST is a registered trademark of Steinberg Media Technologies GmbH.
SSL is a trademark of Solid State Logic; Ozone is a trademark of iZotope; FG-X is a trademark of Slate Digital. They are mentioned only to describe the intended workflow; no affiliation is implied.
