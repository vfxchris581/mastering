# AURUM Master

A professional mastering processor for **macOS (Apple Silicon + Intel)** and **Windows 10/11**, available as a
**standalone application** and a **VST3 plug-in**. Both run the *same* 64-bit DSP engine.

AURUM Master provides the workflow of a modern two-stage mastering processor — a transparent mastering
compressor feeding an intelligent loudness maximizer with four behaviours, frequency-dependent transient
control, true-peak limiting, standards-compliant loudness metering and mastering-grade dither.
All code, branding and artwork are original. AURUM Master is an independent product and is not affiliated
with, endorsed by, or a copy of any commercial product; no claim is made that it sounds identical to one.

![Advanced view](docs/images/plugin_advanced.png)

## Features

**Module A — Mastering compressor**
- Threshold, Ratio (1–20:1), Attack (0.1–100 ms), Release (10–2000 ms), Knee, Input, Makeup, Mix (parallel)
- Program-dependent auto release and slow auto gain ("intelligent level control")
- Stereo-linked or **Mid/Side** operation with independent Mid and Side detection, **M/S Link**, Side threshold offset
- **Gain-Reduction Width**: side GR relative to mid GR (keep width under compression, or narrow)
- Sidechain high-pass and low-pass filters
- Zero latency, log-domain smooth detector, exactly unity gain when not compressing

**Module B — Intelligent loudness maximizer**
- Input Gain, Output Ceiling, LoPunch, Detail, Drive, Transients, Balance, Limiter Amount, Saturation, True Peak
- Four modes with genuinely different DSP (see [docs/DSP.md](docs/DSP.md)):

  | Mode | What changes |
  |---|---|
  | **CLEAR**  | longest S-curve attack, soft knee, slow program-dependent release with a strong low-frequency release floor, no clipping |
  | **TIGHT**  | shorter attack/release, LF tightener (dynamic low shelf on bass bloom), small clip allowance, light even-order saturation |
  | **PUNCHY** | *transient-selective* clip allowance: drum attacks go to an oversampled soft clipper, so the limiter does not duck what follows |
  | **LOUD**   | shortest attack, fast release, permanent + transient clip allowance, stronger level-referenced saturation |

- Look-ahead (5 ms) limiter with *guaranteed* peak control (sliding-minimum + cascaded moving-average gain smoothing)
- Program-dependent and frequency-aware release (no release faster than the low-frequency content can tolerate)
- 8x (44.1/48 kHz), 4x (88.2/96 kHz) or 2x (176.4/192 kHz) linear-phase oversampling of all nonlinear stages
- True-peak detection at ≥ 8x equivalent resolution with parabolic refinement, plus a true-peak safety stage
- Stereo-linked saturation and clipping: pan positions and stereo image are preserved exactly

**Transient engine** — LoPunch (low-band transient enhancement), Detail (high-band transient enhancement),
Transients (attack emphasis or softening), Balance (low/high tilt), Response, LoPunch/Detail frequencies.
1 ms detection look-ahead; zero settings are a bit-exact null.

**Metering** — Integrated / Short-term / Momentary LUFS (ITU-R BS.1770-4, EBU R128 gating), Loudness Range
(EBU Tech 3342), sample-peak, true-peak, RMS and VU meters, stereo correlation, compressor/limiter/clipper/transient
activity meters, loudness histogram, 60-second loudness graph, selectable delivery targets with adjustable tolerance.

**Monitoring** — global bypass (latency-compensated A/B), compressor bypass, maximizer bypass, difference
(processed − original), Mid / Side / Left / Right solo, constant-gain (loudness-matched) monitoring.

**Dither** — Off / 16-bit / 24-bit TPDF with None, Flat, Normal (3rd-order psychoacoustic) or Ultra (9th-order
psychoacoustic) noise shaping; applied as the very last stage, output exactly on the target integer grid.

**Standalone application** — WAV/AIFF/FLAC import, playback with loop and seek, audio device / interface /
sample-rate selection, real-time processing, A/B against the original with loudness matching, offline export
(WAV/AIFF/FLAC, 16/24-bit or 32-bit float, 44.1–192 kHz with high-quality sample-rate conversion), presets,
undo/redo, save/recall of mastering sessions.

**VST3 plug-in** — stereo in/out, every control automatable, presets, full state/session recall, reported latency.

## Quality evidence

The DSP core is framework-free C++17 and is verified by an automated objective test-suite
(`tests/DspTests.cpp`, ~235 checks, run on every CI build). Highlights from the current run
(full numbers in [docs/MEASUREMENTS.md](docs/MEASUREMENTS.md)):

- EBU Tech 3341/3342 loudness test signals at 44.1/48/96/192 kHz: all within ±0.1 LU (LRA within ±1 LU)
- True-peak detector error ≤ 0.001 dB on the EBU-style inter-sample test tones
- Limiter output against an independent 16x reference reconstruction, every mode, +6/+12/+18 dB drive:
  sample peaks never above the ceiling; true peaks within +0.05 dB for programme band-limited to 20 kHz
  (worst case for synthetic full-band white noise up to 22 kHz is reported separately)
- Neutral settings, module bypass and global bypass null to the latency-compensated input (|diff| < 1e-12)
- CLEAR mode THD+N on a steady sine at 4 dB gain reduction: < -55 dB at 40 Hz, ~ -167 dB at 100 Hz and 1 kHz
- Aliasing of the saturation + clipper chain at full drive: ≤ -86 dB relative to the fundamental
- 16/24-bit dither: correct TPDF noise power, output on the integer grid, no noise modulation
- Parameter automation and mode switching every 20 ms: no clicks

These are objective measurements; they do not replace listening. See [docs/MEASUREMENTS.md](docs/MEASUREMENTS.md)
for what is and is not covered.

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
FG-X is a trademark of its respective owner and is referred to only to describe the requested feature scope.
