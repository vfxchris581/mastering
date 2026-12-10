# Changelog

## 2.0.0 — new compressor and maximizer
- Replaced the compressor with an original console-style stereo bus compressor: stepped ratio (2/4/10:1),
  attack (0.1–30 ms) and release (0.1–1.2 s, Auto), RC voltage detector with dB-linear release, program-dependent
  auto release, ratio-dependent soft knee, stereo link, side-chain HPF/LPF, external side-chain (VST3 side-chain
  bus), automatic gain compensation, mix
- Replaced the four-mode maximizer with a Threshold / Ceiling / Character maximizer (Character continuously
  reshapes attack, knee, release and LF behaviour)
- New separate oversampled soft-clip stage (Amount, Shape, Harmonics, bypass) after the maximizer
- New signal flow: input gain -> compressor -> maximizer -> soft clip -> true-peak protection -> output gain -> dither
- Dither headroom so dithered output respects the ceiling
- Removed: maximizer modes, LoPunch, Detail, Transients, Balance, Drive, Saturation, Limiter Amount (previous design)
- Test-suite rewritten for the new modules

## 1.0.0 — initial release
- 64-bit framework-free DSP engine shared by the VST3 plug-in, standalone app and offline exporter
- Mastering compressor (stereo / Mid-Side, M/S link, GR width, sidechain filters, auto release, auto gain, mix)
- Intelligent loudness maximizer with CLEAR / TIGHT / PUNCHY / LOUD modes, transient engine
  (LoPunch, Detail, Transients, Balance, Response), oversampled saturation and transient-aware soft clipping,
  guaranteed look-ahead true-peak limiting with a true-peak safety stage
- BS.1770-4 / EBU R128 loudness metering (M/S/I, LRA, histogram, graph), sample/true peak, RMS, VU, correlation
- TPDF dither 16/24-bit with None / Flat / Normal / Ultra noise shaping
- Monitoring: bypasses, difference, M/S/L/R solo, constant-gain monitoring
- Standalone: WAV/AIFF/FLAC import/playback, device selection, export with SRC, sessions, presets, undo/redo
- Automated objective test-suite; GitHub Actions builds for macOS (universal DMG), Windows (installer), Linux
