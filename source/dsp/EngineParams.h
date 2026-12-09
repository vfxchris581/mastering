// AURUM Master — DSP core: complete engine parameter set (plain values, real units)
#pragma once

namespace mdsp
{
enum class LimiterMode { clear = 0, tight = 1, punchy = 2, loud = 3 };
enum class CompStereoMode { stereoLinked = 0, midSide = 1 };
enum class DitherBits { off = 0, bits16 = 1, bits24 = 2 };
enum class NoiseShape { none = 0, flat = 1, normal = 2, ultra = 3 };
enum class MonitorSolo { off = 0, mid = 1, side = 2, left = 3, right = 4 };

struct EngineParams
{
    // ---------------- global ----------------
    bool globalBypass = false;

    // ---------------- Module A: mastering compressor ----------------
    bool   compEnabled = true;
    double compInputDb = 0.0;          // -12 .. +12
    double compThresholdDb = -12.0;    // -40 .. 0
    double compRatio = 1.5;            // 1 .. 20
    double compAttackMs = 30.0;        // 0.1 .. 100
    double compReleaseMs = 300.0;      // 10 .. 2000
    bool   compAutoRelease = true;     // program-dependent release
    double compKneeDb = 6.0;           // 0 .. 12
    double compMakeupDb = 0.0;         // -12 .. +12
    bool   compAutoMakeup = false;     // slow loudness-preserving gain compensation
    double compMixPct = 100.0;         // 0 .. 100 (parallel)
    CompStereoMode compStereoMode = CompStereoMode::stereoLinked;
    double compMsLinkPct = 100.0;      // 0 .. 100
    double compGrWidthPct = 100.0;     // 0 .. 200 (side GR relative to mid)
    double compSideThresholdOffsetDb = 0.0; // -12 .. +12 (M/S only)
    double compScHpfHz = 20.0;         // 20 (off) .. 500
    double compScLpfHz = 20000.0;      // 1000 .. 20000 (off)

    // ---------------- Module B: intelligent loudness maximizer ----------------
    bool   limEnabled = true;
    LimiterMode limMode = LimiterMode::clear;
    double limInputDb = 0.0;           // 0 .. +24
    double limCeilingDb = -1.0;        // -12 .. 0
    double loPunchPct = 0.0;           // 0 .. 100
    double detailPct = 0.0;            // 0 .. 100
    double drivePct = 0.0;             // 0 .. 100
    double transientsPct = 0.0;        // -100 .. +100
    double balancePct = 0.0;           // -100 (low) .. +100 (high)
    double limiterAmountPct = 100.0;   // 0 .. 100 (100 = all peak control by limiter, lower = more clipping)
    double saturationPct = 0.0;        // 0 .. 100
    bool   truePeak = true;

    // advanced transient engine
    double transientResponsePct = 50.0; // 0 (short) .. 100 (long)
    double loPunchFreqHz = 120.0;      // 40 .. 300
    double detailFreqHz = 4000.0;      // 1500 .. 12000

    // ---------------- dither ----------------
    DitherBits ditherBits = DitherBits::off;
    NoiseShape noiseShape = NoiseShape::normal;

    // ---------------- monitoring (never applied when rendering an export) ----------------
    MonitorSolo solo = MonitorSolo::off;
    bool difference = false;
    bool constantGain = false;
};

} // namespace mdsp
