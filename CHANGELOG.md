# Changelog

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
