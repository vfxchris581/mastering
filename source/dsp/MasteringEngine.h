// AURUM Master — DSP core: the complete mastering engine
//
//  INPUT ─► input meters
//        ─► INPUT GAIN
//        ─► BUS COMPRESSOR (console-style, zero latency)              ── bypass x-fade
//        ─► MAXIMIZER: threshold gain (ceiling − threshold)
//                      → look-ahead true-peak limiter (Character)       ── bypass x-fade vs. delay
//        ─► SOFT CLIP (oversampled 8x/4x/2x, Shape, Harmonics)          ── bypass x-fade vs. delay
//        ─► TRUE-PEAK OUTPUT PROTECTION (1 ms look-ahead)
//        ─► OUTPUT GAIN (≤ 0 dB)
//        ─► DITHER
//        ─► output meters  (= exactly what an export contains)
//        ─► monitoring (constant gain, difference, global A/B, solo) – listening only
//
// Total latency is constant for a sample rate and is independent of every parameter.
#pragma once
#include "Common.h"
#include "EngineParams.h"
#include "BusCompressor.h"
#include "Limiter.h"
#include "SoftClip.h"
#include "Oversampler.h"
#include "Dither.h"
#include "Meters.h"
#include "LoudnessMeter.h"

namespace mdsp
{
/** Maps the continuous Character control (0..10) onto the limiter's behaviour.
    0  = fast & aggressive (short attack window, fast release, hard knee)
    5  = balanced & punchy (medium attack, program-dependent release favouring transients)
    10 = smooth & transparent (long S-curve attack, slow program-dependent release, soft knee,
         strong low-frequency release floor) */
LimiterConfig limiterConfigForCharacter (double character) noexcept;

class MasteringEngine
{
public:
    static constexpr double kLookaheadMs = 5.0;
    static constexpr double kSafetyLookaheadMs = 1.0;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;
    void setMonitoringEnabled (bool e) noexcept { monitoringEnabled = e; }

    /** In-place stereo processing; keyL/keyR = optional external side-chain for the compressor. */
    void process (double* L, double* R, int numSamples, const double* keyL = nullptr, const double* keyR = nullptr) noexcept;

    int getLatencySamples() const noexcept { return totalLatency; }
    double getSampleRate() const noexcept { return fs; }
    int getOversamplingFactor() const noexcept { return osFactor; }

    LevelMeters& inputMeters() noexcept { return inMeters; }
    LevelMeters& outputMeters() noexcept { return outMeters; }
    LoudnessMeter& inputLoudness() noexcept { return inLoud; }
    LoudnessMeter& outputLoudness() noexcept { return outLoud; }
    float takeCompGrL() noexcept { return comp.takeGrL(); }
    float takeCompGrR() noexcept { return comp.takeGrR(); }
    float takeLimiterGr() noexcept { return limiter.takeGr(); }
    float takeProtectionGr() noexcept { return safety.takeGr(); }
    float takeClipDb() noexcept { return clipMeter.exchange (0.0f); }
    float getConstantGainDb() const noexcept { return cgOut.load (std::memory_order_relaxed); }

private:
    void processChunk (double* L, double* R, int n, const double* keyL, const double* keyR) noexcept;

    double fs = 48000;
    int maxBlock = 512, osFactor = 8, osLatency = 0, limLatency = 0, totalLatency = 0;
    EngineParams P;
    bool monitoringEnabled = true;
    double appliedCharacter = -1.0;

    BusCompressor comp;
    LookaheadLimiter limiter, safety;
    Oversampler os;
    SoftClipStage clip;
    Dither dither;
    LevelMeters inMeters, outMeters;
    LoudnessMeter inLoud, outLoud;

    LinearSmoother inGain, outGain, limDrive, ceilSmooth;
    BypassFader compFader, limFader, clipFader, globalFader, diffFader, cgFader;
    DelayLine limBypassDelay[2], clipBypassDelay[2], globalDryDelay[2];

    Biquad cgShelf[4], cgHp[4];
    double cgInE = 0, cgOutE = 0, cgCoef = 0, cgGainDb = 0, cgSmooth = 0;
    std::atomic<float> cgOut { 0.0f }, clipMeter { 0.0f };
    LinearSmoother soloW[4];

    std::vector<double> dryL, dryR, tmpL, tmpR, ceilBuf;
};

} // namespace mdsp
