# AURUM Master — user guide

## Views

* **Easy** — compressor Ratio / Attack / Release, the four maximizer modes, Input Gain, Output Ceiling, LoPunch,
  Detail, input/output meters and loudness read-outs.
* **Advanced** — every control: compressor threshold, knee, makeup, mix, stereo/M-S, M/S link, GR width, side
  threshold, sidechain filters, auto release/gain; Drive, Transients, Balance, Limiter Amount, Saturation,
  transient response and frequencies, True Peak; full metering; dither.

Switching views never changes the sound. The window can be resized from the bottom-right corner.

## Typical workflow

1. Set the **loudness target** (bottom of the meter panel) — e.g. *Spotify / YouTube −14 LUFS*.
2. Choose a **mode**: start with CLEAR; try PUNCHY for drum-driven material, TIGHT for bass-heavy material,
   LOUD when loudness matters more than dynamics.
3. Set the **Output Ceiling** (−1.0 dBTP is the common streaming recommendation) with **True Peak** on.
4. Raise **Input Gain** until the integrated loudness reaches the target. Watch the LIMIT meter: a few dB of
   peak reduction is typical; more than ~6 dB usually means the mix or mode should be reconsidered.
5. Use **LoPunch** and **Detail** to restore low-end impact and top-end definition lost to limiting.
6. Optional: add gentle glue with the **compressor** (e.g. 1.5–2:1, 30 ms attack, auto release, 1–3 dB GR).
7. Compare fairly: enable **Constant Gain** (Match Loudness in the standalone app) and toggle **Bypass / A-B**.
   Use **Difference** to hear exactly what the processing removes or adds.
8. Turn monitoring aids off (Difference / Constant Gain / Solo), set **Dither** to the delivery bit depth, then
   export (standalone) or bounce (DAW).

## Controls

### Compressor
| Control | Range | Notes |
|---|---|---|
| Threshold | −40…0 dB | level (sine-peak equivalent) where compression starts |
| Ratio | 1…20:1 | 1:1 = no compression |
| Attack / Release | 0.1–100 ms / 10–2000 ms | |
| Auto Rel | on/off | program-dependent release |
| Knee | 0–12 dB | |
| Input / Makeup | ±12 dB | |
| Auto Gain | on/off | slow compensation of average gain reduction |
| Mix | 0–100 % | parallel compression |
| Stereo / Mid-Side | | M/S = independent Mid and Side detection |
| M/S Link | 0–100 % | 100 % = Mid and Side follow the larger reduction |
| Side Thr | ±12 dB | Side threshold offset (M/S mode) |
| GR Width | 0–200 % | side GR relative to mid GR; < 100 % keeps width |
| SC HPF / SC LPF | 20–500 Hz / 1–20 kHz | detector filters ("Off" at the extremes) |

### Maximizer
| Control | Range | Notes |
|---|---|---|
| Mode | Clear / Tight / Punchy / Loud | see README |
| Input Gain | 0…+24 dB | drive into the limiter |
| Output Ceiling | −12…0 dB(TP) | |
| LoPunch / Detail | 0–100 % | low / high band transient enhancement |
| Transients | −100…+100 % | + attack emphasis, − attack softening |
| Balance | low…high | tilts LoPunch/Detail |
| Drive | 0–100 % | saturation knee level (density) |
| Saturation | 0–100 % | amount of saturated signal |
| Limiter Amt | 0–100 % | 100 % = all peak control by the limiter; lower = more soft clipping |
| Response | 0–100 % | length of the emphasised attack |
| LoPunch Freq / Detail Freq | 40–300 Hz / 1.5–12 kHz | |
| True Peak | on/off | inter-sample peak limiting |

### Monitoring (listening aids — not for bouncing)
Difference, Constant Gain, Solo (Stereo / Mid / Side / Left / Right), global Bypass. A yellow warning in the
bottom bar shows when any of them is active. They are always ignored by the standalone exporter.

### Dither
Off / 16-bit / 24-bit with None / Flat / Normal / Ultra noise shaping. Use 16-bit + Normal or Ultra for CD;
24-bit for high-resolution delivery; Off when the host does the final word-length reduction or when delivering
32-bit float. Apply dither only once, at the very end of the chain.

## Standalone application

* **Open Audio** — WAV, AIFF, FLAC. Files are converted to the device rate with a high-quality resampler for playback.
* **Play / Stop / Loop**, seek with the position bar. With no file loaded, the audio-interface input is processed
  (enable input in *Audio Settings*; the input is muted by default to avoid feedback).
* **A/B** — original vs processed (latency compensated). **Match Loudness** — constant-gain comparison.
* **Audio Settings** — device, interface, sample rate, buffer size, channels.
* **Export** — WAV/AIFF/FLAC, 16/24-bit or 32-bit float (WAV), source rate or 44.1–192 kHz. Rendered offline at the
  delivery rate with the same engine you hear; dither follows the Dither setting at the export bit depth.
* **Save / Open Session** — `.aurumsession` files store all settings, the preset name, the audio file path,
  playback position and export settings.

## Presets, undo and recall
Factory presets are starting points; user presets are stored as `.aurumpreset` files in
`Documents/VFX Audio/AURUM Master/Presets`. Every parameter change is undoable (Undo/Redo in the header).
In a DAW the complete state (including the preset name and view settings) is saved with the project.
