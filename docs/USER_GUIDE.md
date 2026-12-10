# AURUM Master — user guide

## Views

* **Easy** — compressor Threshold / Ratio / Attack / Release / Makeup / Mix, maximizer Threshold / Ceiling /
  Character, Soft Clip amount, Input and Output gain, meters and loudness read-outs.
* **Advanced** — adds Stereo Link, side-chain HPF/LPF, external side-chain, auto gain, True Peak, clip Shape and
  Harmonics, protection meter, full metering and dither.

## Signal flow

Input gain → bus compressor → maximizer → soft clip → true-peak protection → output gain → dither.

## Typical workflow

1. Choose a **loudness target** (bottom of the meter panel), e.g. *Spotify / YouTube −14 LUFS*.
2. **Glue with the bus compressor**: start at 2:1, attack 10 or 30 ms, release Auto, and lower the Threshold
   until the GR meters move about 1–3 dB on the loudest parts. Slower attacks let drum transients through
   (punch); faster attacks tame them. Add Makeup or enable Auto Gain, and use Mix for parallel compression.
   A side-chain HPF of 60–120 Hz stops the bass from driving the compressor.
3. **Maximizer**: set the **Ceiling** (−1.0 dBTP for streaming, −0.3 for CD/loud masters) with True Peak on,
   then lower the **Threshold** until the integrated loudness reaches the target.
4. **Character**: around 5 for most material; towards 10 for acoustic/dynamic music (smoothest, least
   distortion); towards 0 for maximum loudness and aggression.
5. **Soft Clip**: add 20–50 % for extra density at the same ceiling; Shape controls how round the clipping is,
   Harmonics adds warmth (even order).
6. Compare fairly with **Constant Gain** (Match Loudness in the standalone app) and **Bypass**; use
   **Difference** to hear what the processing changes.
7. Turn monitoring aids off, set **Dither** for the delivery format, then export or bounce.

## Controls

### Bus compressor
| Control | Values |
|---|---|
| Threshold | −40 … 0 dB |
| Ratio | 2:1, 4:1, 10:1 |
| Attack | 0.1, 0.3, 1, 3, 10, 30 ms |
| Release | 0.1, 0.3, 0.6, 1.2 s, Auto (program dependent) |
| Makeup | 0 … +20 dB |
| Auto Gain | static compensation for the threshold/ratio setting |
| Mix | 0 … 100 % (parallel) |
| Stereo Link | 0 … 100 % (100 % = identical gain on both channels) |
| SC HPF / SC LPF | 20–500 Hz / 1–20 kHz ("Off" at the extremes) |
| Ext SC | key from the VST3 side-chain input (enable the side-chain bus in your DAW) |

### Maximizer
| Control | Values |
|---|---|
| Threshold | −30 … 0 dB — peaks at the threshold are raised to the ceiling |
| Ceiling | −12 … 0 dB(TP), quick buttons −1.0 / −0.3 |
| Character | 0 fast & aggressive … 5 balanced & punchy … 10 smooth & transparent |
| True Peak | inter-sample peak limiting |

### Soft clip
| Control | Values |
|---|---|
| Soft Clip | 0 … 100 % (up to 6 dB of added density) |
| Shape | smooth … firm knee |
| Harmonics | odd (symmetric) … added even-order |
| On | stage bypass |

### Input / Output
Input gain (±24 dB) before the compressor; Output gain (−24 … 0 dB) after true-peak protection.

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
