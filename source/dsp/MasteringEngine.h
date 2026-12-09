// AURUM Master — DSP core: the complete mastering engine
//
// Signal flow (64-bit floating point throughout):
//
//  in ─┬─► [input meters + loudness]
//      │
//      ├─► Module A: Compressor (zero latency) ──► (bypass x-fade)
//      │
//      ├─► Module B: Maximizer (fixed latency, identical for every mode)
//      │     input gain
//      │     → transient engine (LoPunch / Detail / Transients / Balance)
//      │     → LF tightener (TIGHT mode)
//      │     → [OS block 1] saturation (Drive / Saturation)
//      │     → look-ahead true-peak limiter (mode-specific behaviour)
//      │     → [OS block 2] transient-aware soft clipper (PUNCHY / LOUD / low Limiter Amount)
//      │     → true-peak safety limiter (guards against reconstruction overshoot)
//      │   ──► (bypass x-fade against a latency-matched delay)
//      │
//      ├─► Dither (final word-length stage)
//      ├─► [output meters + loudness, GR meters]          ◄── this is what an export contains
//      │
//      └─► Monitoring (plug-in output / standalone listening only):
//            global bypass (latency-compensated), constant-gain, difference, solo M/S/L/R
//
// The OS blocks are only engaged when their nonlinear stage is in use; when idle
// the audio takes a latency-matched bit-exact delay path (with click-free crossfade),
// so CLEAR mode at neutral settings nulls perfectly against the dry signal.
#pragma once
#include "Common.h"
#include "EngineParams.h"
#include "Compressor.h"
#include "TransientEngine.h"
#include "Saturation.h"
#include "Limiter.h"
#include "Oversampler.h"
#include "Dither.h"
#include "Meters.h"
#include "LoudnessMeter.h"

namespace mdsp
{
/** Per-mode maximizer behaviour. Exposed for documentation/tests. */
LimiterConfig limiterConfigForMode (LimiterMode m) noexcept;
double saturationBiasForMode (LimiterMode m) noexcept;

class MasteringEngine
{
public:
    static constexpr double kLookaheadMs = 5.0;
    static constexpr double kSafetyLookaheadMs = 1.0;

    /** Allocates everything. Call off the audio thread. */
    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Copies parameters; cheap, allocation-free; call once per (sub)block. */
    void setParams (const EngineParams& p) noexcept;
    /** When false, the monitoring section is skipped (used for offline export). */
    void setMonitoringEnabled (bool e) noexcept { monitoringEnabled = e; }

    /** In-place stereo processing of any length (internally chunked). */
    void process (double* L, double* R, int numSamples) noexcept;

    /** Constant total latency in samples (independent of all parameters). */
    int getLatencySamples() const noexcept { return totalLatency; }
    double getSampleRate() const noexcept { return fs; }
    int getOversamplingFactor() const noexcept { return osFactor; }

    // ---- metering access (thread-safe) ----
    LevelMeters& inputMeters() noexcept { return inMeters; }
    LevelMeters& outputMeters() noexcept { return outMeters; }
    LoudnessMeter& inputLoudness() noexcept { return inLoud; }
    LoudnessMeter& outputLoudness() noexcept { return outLoud; }
    float takeCompGrA() noexcept { return comp.takeGrA(); }
    float takeCompGrB() noexcept { return comp.takeGrB(); }
    float takeLimiterGr() noexcept { return std::max (0.0f, limiter.takeGr()) + std::max (0.0f, safety.takeGr()); }
    float takeClipDb() noexcept { return clipMeter.exchange (0.0f); }
    float takeLowPunch() noexcept { return transient.takeLowBoost(); }
    float takeHighDetail() noexcept { return transient.takeHighBoost(); }
    float getConstantGainDb() const noexcept { return cgOut.load (std::memory_order_relaxed); }

    // ---- test hooks ----
    double getSafetyLastGainDb() const noexcept { return safety.getLastGainDb(); }
    float takeSafetyGr() noexcept { return safety.takeGr(); }

private:
    void processChunk (double* L, double* R, int n) noexcept;
    void runMaximizer (double* L, double* R, int n) noexcept;
    void applyModeConfig() noexcept;

    double fs = 48000;
    int maxBlock = 512, osFactor = 4, osLatency = 0, maxLatency = 0, totalLatency = 0;
    EngineParams P;
    bool monitoringEnabled = true;
    LimiterMode appliedMode = LimiterMode::clear;
    double appliedAmount = -1, appliedTp = -1;

    // modules
    Compressor comp;
    TransientEngine transient;
    LfTightener tightener;
    Saturator saturator;
    LookaheadLimiter limiter, safety;
    Oversampler os1, os2;
    Dither dither;
    LevelMeters inMeters, outMeters;
    LoudnessMeter inLoud, outLoud;

    // gains / faders
    LinearSmoother limInGain, ceilSmooth;
    BypassFader compFader, limFader, globalFader, os1Fader, os2Fader, diffFader, cgFader;
    DelayLine maxDryDelay[2], os1Delay[2], os2Delay[2], globalDryDelay[2], diffDryDelay[2];

    // constant-gain monitoring
    Biquad cgShelf[4], cgHp[4];
    double cgInE = 0, cgOutE = 0, cgCoef = 0, cgGainDb = 0, cgSmooth = 0;
    std::atomic<float> cgOut { 0.0f };
    std::atomic<float> clipMeter { 0.0f };

    // solo transitions
    LinearSmoother soloW[4]; // weights for L->L, R->L, L->R, R->R mixing matrix

    // allowance alignment for the OS clipper
    static constexpr int kAllowRing = 512;
    double allowRing[kAllowRing] {}, ceilRing[kAllowRing] {};
    int allowPos = 0;

    // scratch (allocated in prepare)
    std::vector<double> dryL, dryR, tmpL, tmpR, tmp2L, tmp2R, allow, ceilBuf, ceilAligned;
};

} // namespace mdsp
