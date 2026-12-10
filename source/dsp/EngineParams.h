// AURUM Master — DSP core: complete engine parameter set (plain values, real units)
//
// Signal flow: input gain -> bus compressor -> maximizer (threshold/ceiling/character)
//              -> soft clip -> true-peak output protection -> output gain -> dither
#pragma once

namespace mdsp
{
enum class DitherBits { off = 0, bits16 = 1, bits24 = 2 };
enum class NoiseShape { none = 0, flat = 1, normal = 2, ultra = 3 };
enum class MonitorSolo { off = 0, mid = 1, side = 2, left = 3, right = 4 };

/** Stepped controls of the bus compressor (as on the classic console bus compressor). */
struct BusCompSteps
{
    static constexpr int kNumRatios = 3;
    static constexpr double ratios[kNumRatios] = { 2.0, 4.0, 10.0 };
    static constexpr int kNumAttacks = 6;
    static constexpr double attacksMs[kNumAttacks] = { 0.1, 0.3, 1.0, 3.0, 10.0, 30.0 };
    static constexpr int kNumReleases = 5; // index 4 = Auto
    static constexpr double releasesSec[kNumReleases] = { 0.1, 0.3, 0.6, 1.2, -1.0 };
    static constexpr int kAutoRelease = 4;
};

struct EngineParams
{
    // ---------------- global ----------------
    bool   globalBypass = false;
    double inputGainDb = 0.0;          // -24 .. +24
    double outputGainDb = 0.0;         // -24 .. 0  (after true-peak protection, never exceeds the ceiling)

    // ---------------- bus compressor ----------------
    bool   compEnabled = true;
    double compThresholdDb = -10.0;    // -40 .. 0
    int    compRatioIndex = 0;         // 2:1, 4:1, 10:1
    int    compAttackIndex = 4;        // 0.1, 0.3, 1, 3, 10, 30 ms
    int    compReleaseIndex = 4;       // 0.1, 0.3, 0.6, 1.2 s, Auto
    double compMakeupDb = 0.0;         // 0 .. +20
    bool   compAutoGain = false;       // static make-up for the threshold/ratio setting
    double compMixPct = 100.0;         // 0 .. 100 (parallel)
    double compLinkPct = 100.0;        // 0 .. 100 (stereo-linked detection)
    double compScHpfHz = 20.0;         // 20 (off) .. 500
    double compScLpfHz = 20000.0;      // 1000 .. 20000 (off)
    bool   compExternalSc = false;     // key from the external sidechain input (VST3)

    // ---------------- maximizer ----------------
    bool   limEnabled = true;
    double limThresholdDb = -1.0;      // -30 .. 0 dBFS : input peaks at the threshold are raised to the ceiling
    double limCeilingDb = -1.0;        // -12 .. 0 dB(TP)
    double limCharacter = 5.0;         // 0 fast/aggressive .. 5 balanced/punchy .. 10 smooth/transparent
    bool   truePeak = true;

    // ---------------- soft clip ----------------
    bool   clipEnabled = true;
    double clipAmountPct = 0.0;        // 0 .. 100 (0 = stage idle, bit-exact)
    double clipShapePct = 30.0;        // 0 smooth .. 100 hard knee
    double clipHarmonicsPct = 0.0;     // 0 odd (symmetric) .. 100 added even-order

    // ---------------- dither ----------------
    DitherBits ditherBits = DitherBits::off;
    NoiseShape noiseShape = NoiseShape::normal;

    // ---------------- monitoring (never applied when rendering an export) ----------------
    MonitorSolo solo = MonitorSolo::off;
    bool difference = false;
    bool constantGain = false;
};

} // namespace mdsp
