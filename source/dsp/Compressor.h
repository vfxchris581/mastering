// AURUM Master — DSP core: Module A, mastering compressor
//
// Feed-forward, log-domain design:
//   sidechain HPF/LPF -> short RMS detector (stereo-max or independent M/S)
//   -> soft-knee gain computer -> smooth decoupled attack/release (Giannoulis et al.)
//   with optional program-dependent release -> M/S link -> GR width -> makeup/mix.
// With ratio 1:1 (or signal below threshold - knee/2) the gain is exactly unity.
#pragma once
#include "Common.h"
#include "Filters.h"
#include "EngineParams.h"

namespace mdsp
{
class Compressor
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;
    /** In-place stereo processing. Zero latency. */
    void process (double* L, double* R, int n) noexcept;

    /** UI: max gain reduction (positive dB) since previous call, mid/L and side/R. */
    float takeGrA() noexcept { return grA.exchange (0.0f); }
    float takeGrB() noexcept { return grB.exchange (0.0f); }
    /** Current (instantaneous) GR for tests. */
    double getCurrentGrDbA() const noexcept { return yA; }
    double getCurrentGrDbB() const noexcept { return yB; }

    /** Static gain computer, positive dB of reduction. */
    static double computeGr (double levelDb, double thrDb, double ratio, double kneeDb) noexcept
    {
        const double over = levelDb - thrDb;
        const double slope = 1.0 - 1.0 / std::max (1.0, ratio);
        if (kneeDb > 0.0 && 2.0 * std::abs (over) <= kneeDb)
            return slope * (over + 0.5 * kneeDb) * (over + 0.5 * kneeDb) / (2.0 * kneeDb);
        return over > 0.0 ? slope * over : 0.0;
    }

private:
    double smoothGr (double target, double& y1, double& yL, double& avg) noexcept;

    double fs = 48000;
    EngineParams P;
    Biquad hpf[2], lpf[2];
    bool hpfOn = false, lpfOn = false;
    double msA = 0, msB = 0, rmsCoef = 0;
    double y1A = 0, yA = 0, avgA = 0, y1B = 0, yB = 0, avgB = 0;
    double attCoef = 0, relCoef = 0, relFastCoef = 0, relSlowCoef = 0, avgCoef = 0;
    double autoMakeupDb = 0, autoMakeupCoef = 0;
    LinearSmoother inGain, makeup, mix, thr, ratio, knee, link, width, sideOff;
    double lastHpf = -1, lastLpf = -1;
    std::atomic<float> grA { 0.0f }, grB { 0.0f };
};

} // namespace mdsp
