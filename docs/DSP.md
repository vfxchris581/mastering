# AURUM Master — DSP design

All processing is 64-bit floating point. The engine (`source/dsp`) has no framework dependency; the VST3
plug-in, the standalone application and the offline exporter all instantiate the same `mdsp::MasteringEngine`.

## Signal flow

```
in ─► input meters (peak / TP / RMS / VU / BS.1770)
   ─► Module A  Compressor ─────────────────────────────── (bypass x-fade, zero latency)
   ─► Module B  Maximizer  ─────────────────────────────── (bypass x-fade against latency-matched delay)
        input gain
        → transient engine (LoPunch / Detail / Transients / Balance, 1 ms look-ahead)
        → LF tightener (TIGHT mode)
        → [OS block 1]  stereo-linked level-referenced saturation (Drive / Saturation)
        → look-ahead true-peak limiter (mode-specific)
        → [OS block 2]  stereo-linked, transient-aware soft clipper
        → true-peak safety limiter (1 ms look-ahead)
   ─► dither (final word length)
   ─► output meters (this is exactly what an export contains)
   ─► monitoring: constant gain → difference → global bypass/A-B → solo matrix   (listening only)
```

Latency is constant for a given sample rate (it never changes with mode or settings), e.g. 567 samples
(12.9 ms) at 44.1 kHz and 924 samples (9.6 ms) at 96 kHz, and is reported to the host.

## Module A – compressor (`Compressor.cpp`)

* Detector: optional 2nd-order Butterworth sidechain HPF / LPF, 4 ms mean-square detector (low ripple, stays fast),
  converted to a sine-peak-equivalent level so the threshold reads like a peak level.
* Gain computer: soft knee (quadratic), ratio 1–20:1. Ratio 1:1 or levels below the knee are exactly unity.
* Ballistics: smooth decoupled peak detector in the log domain (Giannoulis, Massberg & Reiss, JAES 2012):
  release stage feeding an attack stage. *Auto release* interpolates between 0.35x and 1.6x the release time
  depending on how far the momentary GR exceeds its 1.5 s average: transient GR recovers quickly, sustained
  GR slowly (no pumping on dense material, no dulled transients on sparse material).
* Stereo: linked (max of L/R detectors) or Mid/Side (independent detectors, Side threshold offset).
  *M/S Link* blends each side's GR toward the larger of the two. *GR Width* scales the side GR relative to mid
  GR (0–200 %) in both modes; gains are applied in M/S, which for equal gains is identical to L/R gain.
* Auto gain: optional slow (3 s) compensation of the average mid GR.

## Transient engine (`TransientEngine.cpp`)

Detection is level-independent: short RMS pre-detectors feed fast/slow envelope followers and the transient
amount is their ratio in dB. High-band and full-band detectors use *attack-only* followers (shared release),
so only rising level counts; the low band keeps a longer emphasis window (kick body). Gains drive
topology-preserving state-variable shelves (Zavalishin/Simper), which are modulation-stable and bit-exact
identity at 0 dB. A 1 ms look-ahead lets the very first cycle of an attack be shaped.

* **LoPunch** — dynamic low shelf (40–300 Hz) on low-band transients, up to ~+7.8 dB (150 % with Transients)
* **Detail** — dynamic high shelf (1.5–12 kHz) on high-band transients
* **Transients** — positive: adds to both bands; negative: full-band attack softening (up to −8 dB)
* **Balance** — tilts the enhancement towards low or high
* **Response** — length of the emphasised attack portion

## Module B – maximizer

### Look-ahead limiter (`Limiter.cpp`)

1. Detection: stereo-linked true peak (see below) or sample peak.
2. Required gain `r[n]` (dB) = knee curve that is never above `min(0, T − peak)`, `T = ceiling + allowance`.
3. Release: `e[n] = min(r[n], c·e[n−1])` — instant attack, exponential release in dB. The release time is
   *program dependent* (spikes above the GR average recover fast) and *frequency aware*: it can never be shorter
   than `lfRatio × tLF`, where `lfRatio` is the share of energy below 150 Hz, so bass is not modulated within
   its own period (the main source of limiter distortion).
4. Sliding minimum over `H = lookahead + 2` samples (monotonic deque, O(1)).
5. Two cascaded moving averages (total support ≤ lookahead + 1): an S-shaped attack whose length is the mode's
   attack. Lengths change by one sample per sample when the mode changes (no gain steps).
6. Audio is delayed by `lookahead + 1 + detector latency`.

Because every stage can only lower the gain relative to every `r[]` inside its window, the gain applied to
each sample is ≤ the gain required for *both* adjacent inter-sample intervals: peak control is guaranteed by
construction, not approximated.

### Modes (`MasteringEngine.cpp`, `limiterConfigForMode`)

| | attack | knee | release fast/slow | LF floor | clip allowance (base + transient) | saturation |
|---|---|---|---|---|---|---|
| CLEAR  | 4.5 ms | 1.5 dB | 60 / 500 ms | 90 ms | 0 + 0 dB | none |
| TIGHT  | 2.0 ms | 0.5 dB | 25 / 200 ms | 55 ms | 0.3 + 0.4 dB | light, even-order; LF tightener on |
| PUNCHY | 1.5 ms | 0 | 45 / 400 ms | 70 ms | 0 + 4.0 dB (transients only) | very light even-order |
| LOUD   | 0.7 ms | 0 | 8 / 120 ms | 40 ms | 1.5 + 2.0 dB | 35 % base mix, +25 % drive, strong even-order |

*Limiter Amount* below 100 % adds up to 2.5 dB of extra allowance (more peak control by the clipper).
"Transientness" compares a peak envelope with a 15 ms hold (steady tones read as non-transient) against an
80 ms-attack envelope of it, so a drum hit counts as transient for its first ~50–100 ms.

### Oversampled nonlinear stages (`Oversampler.cpp`, `Saturation.h`)

Linear-phase half-band FIR cascades designed at start-up with a Kaiser window (120 dB stop band; pass band to
0.4535·fs = 20 kHz at 44.1 kHz). Tap counts make the up+down latency an exact integer number of base samples
so dry/wet paths align sample-exactly. 8x at ≤ 50 kHz, 4x at ≤ 100 kHz, 2x above. When a stage is idle the audio
takes a latency-matched, bit-exact delay path (20 ms cross-fade on change), which is why CLEAR at neutral
settings nulls perfectly.

* **Saturation** — `f(x) = r·(tanh(x/r + b) − tanh b)/sech²b`, unity small-signal gain, bias `b` for even
  harmonics, DC blocker; *Drive* places the knee `r` from +6 dB to −6 dB relative to the ceiling, and a make-up
  `G = c/f(c)` keeps a ceiling-level signal at the ceiling, so Drive adds density rather than lowering level.
  *Saturation* is the wet/dry amount. Stereo-linked (dominant-channel curve, common gain).
* **Soft clipper** — identity below `a = 2c − m`, then `a + (c − a)·tanh((|x| − a)/(c − a))`: slope 1 and
  curvature 0 at the knee (C2), asymptotic to the ceiling, no hard corner. Its allowance and ceiling are
  delivered time-aligned by the limiter, so it completes exactly the job the limiter left for it. Stereo-linked.

### True peak (`TruePeak.cpp`)

Polyphase windowed-sinc interpolator, 64 taps per phase (Kaiser β = 7, flat to ~20.5 kHz at 44.1 kHz), 8 phases at
≤ 50 kHz (4 at ≤ 100 kHz, 2 above), followed by a parabolic fit through the largest sub-sample value and its
neighbours. This exceeds the 4x resolution of ITU-R BS.1770-4 Annex 2, whose classic implementation can
under-read by up to ~0.5 dB near Nyquist. The final safety limiter uses the same detector with a 1 ms
look-ahead to absorb the small reconstruction overshoot of the down-sampled clipper output.

## Metering (`LoudnessMeter.cpp`, `Meters.h`)

* K-weighting from the analog prototype for any sample rate (reproduces the BS.1770 48 kHz coefficients).
* Momentary 400 ms / short-term 3 s windows updated every 100 ms.
* Integrated: 400 ms blocks with 75 % overlap, absolute gate −70 LUFS, relative gate −10 LU, computed from a
  0.01 LU histogram that also accumulates exact block energies (no storage growth, no audio-thread allocation).
* LRA (EBU Tech 3342): short-term values, −70 LUFS absolute and −20 LU relative gate, P95 − P10.
* RMS (300 ms), VU (critically damped, 99 % in 300 ms, sine-RMS calibrated, 0 VU = −18 dBFS), correlation (300 ms).
* All results are published through atomics; the UI never locks the audio thread.

## Dither (`Dither.h`)

Error-feedback quantiser `w = x − Σ hₖ e[n−k]`, `y = Q(w + d)`, `e = y − w`, TPDF `d` (±1 LSB). Shapes: None,
Flat (`1 − 0.5z⁻¹`), Normal (3-tap E-weighted, Wannamaker), Ultra (9-tap F-weighted, Wannamaker); above 50 kHz
Normal/Ultra use `(1 − z⁻¹)²` / `(1 − z⁻¹)³` to move the noise above the audio band. Output is clamped to the
legal integer range with a bounded error feedback (no limit cycles).

## Real-time safety

* No allocation, locks or I/O on the audio thread (all buffers are sized in `prepare`; the standalone file player
  reads from an immutable in-memory buffer under a try-lock and decodes/resamples on a worker thread).
* Flush-to-zero/denormals-are-zero during processing plus anti-denormal offsets in recursive filters.
* All gains/parameters are smoothed per sample; module bypasses, oversampling-path changes and solo changes are
  cross-faded.
* Parameters are read once per processing block (JUCE delivers automation per block) and then smoothed per
  sample inside the engine.
