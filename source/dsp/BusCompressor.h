// AURUM Master — DSP core: console-style stereo bus compressor (original implementation)
//
// Modelled on the *behaviour* of the classic VCA stereo bus compressor found in large-format
// consoles, written from scratch:
//
//  * Stepped controls: ratio 2/4/10:1, attack 0.1–30 ms, release 0.1/0.3/0.6/1.2 s or Auto.
//  * Analog-style side-chain: full-wave rectifier -> RC peak detector working on the *voltage*
//    (linear) envelope. Because the RC discharge is exponential in voltage, gain recovery is
//    linear in dB per second – the smooth, even release that gives bus compression its "glue".
//    Fast attack settings let the detector follow low-frequency waveforms, which produces the
//    characterful, slightly gritty grab of the hardware when pushed (and stays clean at the
//    slower attack settings used for transparent glue).
//  * Auto release: two branches – the fast detector (~0.1 s release) and a slow gain-reduction
//    memory that only builds up under sustained compression (~0.8 s charge, ~1.2 s discharge,
//    in dB). The larger wins, so drum hits recover quickly while sustained compression releases
//    slowly (program dependent, no pumping on dense material).
//  * Ratio-dependent soft knee (wide and gentle at 2:1, firmer at 10:1).
//  * Stereo link 0–100 %: blends per-channel detection with linked (max) detection; at 100 % both
//    channels always receive identical gain, so the stereo image cannot shift.
//  * Side-chain high-pass / low-pass, optional external key input.
//  * Make-up, optional automatic gain compensation (static, from threshold and ratio), parallel mix.
// Zero latency. When the detector is below the knee the gain is exactly unity.
#pragma once
#include "Common.h"
#include "Filters.h"
#include "EngineParams.h"

namespace mdsp
{
class BusCompressor
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;
    /** In-place. keyL/keyR: optional external side-chain (used when compExternalSc is set). */
    void process (double* L, double* R, int n, const double* keyL = nullptr, const double* keyR = nullptr) noexcept;

    /** UI: max gain reduction (positive dB) since previous call, left / right. */
    float takeGrL() noexcept { return grMeter[0].exchange (0.0f); }
    float takeGrR() noexcept { return grMeter[1].exchange (0.0f); }
    double getCurrentGrDb (int ch) const noexcept { return lastGr[ch]; }

    /** Static curve (positive dB of gain reduction) for a detector level in dBFS. */
    static double staticGr (double levelDb, double thrDb, double ratio) noexcept;
    static double kneeWidthDb (double ratio) noexcept { return ratio <= 2.5 ? 10.0 : (ratio <= 5.0 ? 6.0 : 3.0); }
    /** Automatic gain compensation (dB) used when compAutoGain is on. */
    static double autoGainDb (double thrDb, double ratio) noexcept;
    /** Gain computer with explicit slope (1 - 1/ratio) and knee width (used with smoothed values). */
    static double computeGr (double levelDb, double thrDb, double slope, double kneeDb) noexcept
    {
        const double over = levelDb - thrDb;
        if (2.0 * over <= -kneeDb) return 0.0;
        if (2.0 * over < kneeDb) return slope * (over + 0.5 * kneeDb) * (over + 0.5 * kneeDb) / (2.0 * kneeDb);
        return slope * over;
    }

private:
    double fs = 48000;
    EngineParams P;
    Biquad hpf[2], lpf[2];
    bool hpfOn = false, lpfOn = false;
    double lastHpf = -1, lastLpf = -1;
    double ratio = 2.0;
    bool autoRel = true;
    // detector state per channel: fast branch, slow branch (auto)
    double envFast[2] {}, grSlow[2] {};
    double attCoef = 0, relCoef = 0, autoFastRel = 0, autoSlowAtt = 0, autoSlowRel = 0;
    LinearSmoother thr, makeup, mix, link, slopeS, kneeS; // ratio switches glide (no gain steps)
    double lastGr[2] {};
    std::atomic<float> grMeter[2] {};
};

} // namespace mdsp
