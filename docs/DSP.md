# AURUM Master — DSP design

All processing is 64-bit floating point. The engine (`source/dsp`) has no framework dependency; the VST3
plug-in, the standalone application and the offline exporter all run the same `mdsp::MasteringEngine`.

## Signal flow

```
INPUT ─► input meters
      ─► INPUT GAIN
      ─► BUS COMPRESSOR (zero latency)                                  bypass: x-fade
      ─► MAXIMIZER  threshold gain (ceiling − threshold) → look-ahead limiter   bypass: x-fade vs. delay
      ─► SOFT CLIP  (8x / 4x / 2x oversampled)                          bypass: x-fade vs. bit-exact delay
      ─► TRUE-PEAK OUTPUT PROTECTION (1 ms look-ahead)
      ─► OUTPUT GAIN (attenuation only)
      ─► DITHER
      ─► output meters  (= exactly what an export contains)
      ─► monitoring: constant gain → difference → global A/B → solo     (listening only)
```

Latency is constant for a given rate (e.g. 450 samples / 9.4 ms at 48 kHz) and independent of all settings.

## Bus compressor (`BusCompressor.cpp`)

An original implementation of the *behaviour* of a console VCA stereo bus compressor.

* **Stepped controls** — ratio 2/4/10:1, attack 0.1–30 ms, release 0.1/0.3/0.6/1.2 s or Auto.
* **Detector** — full-wave rectifier into an RC peak detector working on the *voltage* (linear) envelope:
  attack charges towards the rectified level with the attack time constant; release discharges exponentially.
  Because voltage decays exponentially, the gain recovers **linearly in dB per second** — the even, musical
  release associated with bus compression "glue". The detector settles slightly below the waveform peak, like
  the analog circuit (static-curve tests allow 0.5 dB for this).
* **Character** — at the fastest attack/release the detector partially follows low-frequency waveforms,
  producing the gritty, grabby sound of the hardware when pushed; at 10–30 ms / 0.6–1.2 s it is clean
  (measured: −87 dB THD+N at 1 kHz, −67 dB at 100 Hz with 2:1, 30 ms, 1.2 s).
* **Auto release** — the fast detector (0.1 s) plus a slow gain-reduction memory that only builds up under
  sustained compression (0.8 s charge, 1.2 s discharge, in dB); the larger wins. Measured: recovery after a
  50 ms burst ≈ 0.3 s, after 3 s of compression ≈ 2.1 s.
* **Gain computer** — soft knee whose width depends on the ratio (10 dB at 2:1, 6 dB at 4:1, 3 dB at 10:1);
  ratio changes glide over 30 ms (no gain steps). Below the knee the gain is exactly 1.
* **Stereo link** 0–100 % — per-channel rectified level blended towards the larger channel; at 100 % both
  channels receive identical gain, so the image cannot shift.
* **Side-chain** — 2nd-order HPF (20 Hz = off … 500 Hz) and LPF (1 kHz … 20 kHz = off); optional external key
  from the VST3 side-chain bus.
* **Makeup**, **automatic gain compensation** (half the static reduction a 0 dBFS peak would receive) and
  **Mix** (parallel, sample-aligned because the compressor has no latency).

## Maximizer (`Limiter.cpp`, `limiterConfigForCharacter`)

* **Threshold** — the signal is raised by (ceiling − threshold), so a peak at the threshold is brought exactly to
  the ceiling; lower threshold = louder.
* **Limiter core** — stereo-linked true-peak detection → required gain (knee never above the hard requirement) →
  instant-attack, adaptive release in dB → sliding minimum over the 5 ms look-ahead → two cascaded moving averages
  (S-shaped attack). Every stage can only lower the gain relative to every requirement in its window and the audio
  is delayed accordingly, so peak control is *guaranteed* rather than approximated.
* **Release intelligence** — program dependent (gain-reduction spikes above the running average recover with the
  fast time, sustained reduction with the slow time) and frequency aware (release never shorter than
  `lfRatio × tLF`, so bass is not modulated inside its own period).
* **Character 0–10** (`e` = smooth S-mapping of the control):

  | | 0 (fast) | 5 (punchy) | 10 (smooth) |
  |---|---|---|---|
  | attack window | 0.25 ms | 2.5 ms | 4.75 ms |
  | knee | 0 dB | 1 dB | 2 dB |
  | transient / sustained release | 4 / 30 ms | 42 / 365 ms | 80 / 700 ms |
  | release memory | 0.15 s | 0.78 s | 1.4 s |
  | LF release floor | 15 ms | 62 ms | 110 ms |

  Box-filter lengths morph by one sample per sample, so Character can be automated without clicks.
* **True peak** — 64-tap/phase windowed-sinc interpolator at 8 phases (≤ 50 kHz), 4 (≤ 100 kHz) or 2,
  plus parabolic refinement; exceeds the 4x resolution of ITU-R BS.1770-4 Annex 2.

## Soft clip (`SoftClip.h`)

After the maximizer its input peaks are at the ceiling `c`. Amount A (0–6 dB) lowers the clip knee to
`k = c·10^(−A/20)`; a make-up then returns the largest peak exactly to `c`, so the body of the signal becomes up
to A dB denser:

    y = G·k·(f(x/k + b) − f(b)) / f′(b),   f(u) = u / (1 + |u|^n)^(1/n)

* **Shape**: n = 2 (round knee) … 12 (firm knee). The curve never has a hard corner, which keeps aliasing low.
* **Harmonics**: bias b = 0 … 0.35 adds even-order harmonics (2nd harmonic −139 dB → −17 dB on a full-scale
  tone); a 1 Hz DC blocker removes the offset.
* Stereo-linked (dominant-channel curve, common gain); runs at 8x (≤ 50 kHz), 4x (≤ 100 kHz) or 2x through
  linear-phase half-band FIR cascades (120 dB stop band, integer-sample latency). At 0 % or bypassed the audio
  takes a bit-exact latency-matched delay path.

## True-peak output protection, output gain, dither

A second look-ahead limiter (1 ms, same detector) absorbs the small reconstruction overshoot that clipping and
down-sampling can create. Output gain is attenuation only, then dither: TPDF error-feedback quantiser with
None / Flat / Normal (3-tap E-weighted) / Ultra (9-tap F-weighted) shaping (`(1 − z⁻¹)²/³` above 50 kHz). When
dither is on, the internal ceiling is lowered by the worst-case dither excursion (2–16 LSB) so the dithered output
also respects the ceiling.

## Metering

BS.1770-4 K-weighting for any rate; momentary/short-term windows every 100 ms; integrated with −70 LUFS / −10 LU
gating; LRA per EBU Tech 3342; RMS, VU, correlation; all published through atomics (lock-free UI).

## Real-time safety

No allocation, locks or I/O on the audio thread; flush-to-zero plus anti-denormal offsets; all gains smoothed per
sample; bypasses, oversampling-path changes and solo changes cross-faded. JUCE delivers automation per processing
block; the engine then smooths every parameter per sample.
