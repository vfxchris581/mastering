// AURUM Master — DSP core: linear-phase polyphase oversampling
//
// Cascaded half-band FIR stages designed with a Kaiser window at prepare time.
//  * Stage 1 (base <-> 2x): 120 dB stop-band, pass-band edge 0.4535*fs (20 kHz @ 44.1k)
//  * Stage 2 (2x  <-> 4x):  120 dB stop-band, relaxed transition
//  * Stage 3 (4x  <-> 8x):  120 dB stop-band, very relaxed transition
// Tap counts are chosen so the total up+down latency is an exact integer number of
// base-rate samples; dry/wet paths can therefore be aligned sample-exactly.
#pragma once
#include "Common.h"

namespace mdsp
{
/** Kaiser-windowed half-band low-pass, length N (odd), normalised so sum(h) == 1. */
std::vector<double> designHalfBand (int numTaps, double stopbandDb);

/** Modified Bessel function of the first kind, order 0. */
double besselI0 (double x) noexcept;

class HalfBandStage
{
public:
    void prepare (const std::vector<double>& taps, int maxInputBlock);
    void reset() noexcept;
    /** in: n samples, out: 2n samples */
    void upsample (const double* in, double* out, int n) noexcept;
    /** in: 2n samples, out: n samples */
    void downsample (const double* in, double* out, int n) noexcept;
    /** latency of one filter pass, in samples of the HIGH rate */
    int getFilterLatencyHighRate() const noexcept { return (int) (h.size() - 1) / 2; }
private:
    std::vector<double> h;
    // polyphase components: phase p contains taps h[2j+p]; only non-zero taps are stored
    struct Tap { int idx; double c; };
    std::vector<Tap> ph[2];
    std::vector<double> upHist, dnHistEven, dnHistOdd;
    int upPos = 0, dnPos = 0, histLen = 0;
};

/** Stereo oversampler, factor 1, 2, 4 or 8. */
class Oversampler
{
public:
    void prepare (int factor, int maxBlock);
    void reset() noexcept;
    int getFactor() const noexcept { return factor; }
    /** Integer base-rate latency of up+down. */
    int getLatencyBaseSamples() const noexcept { return latency; }

    /** Upsample both channels. Returns pointers to internal oversampled buffers of n*factor. */
    void up (const double* inL, const double* inR, int n) noexcept;
    double* osL() noexcept { return bufL[numStages].data(); }
    double* osR() noexcept { return bufR[numStages].data(); }
    /** Downsample internal oversampled buffers (after in-place processing) into outputs. */
    void down (double* outL, double* outR, int n) noexcept;
private:
    int factor = 1, numStages = 0, latency = 0, maxBlock = 0;
    HalfBandStage stL[3], stR[3];
    std::vector<double> bufL[4], bufR[4];
};

} // namespace mdsp
