// AURUM Master — DSP core: transient engine
//
// Frequency-dependent transient shaping placed in front of the limiter so attack
// energy that the limiter will later have to control is emphasised musically:
//   * LoPunch  – dynamic low shelf driven by low-band (kick/bass) transient detection
//   * Detail   – dynamic high shelf driven by high-band (snare/hat/pick) transient detection
//   * Transients – full-band attack emphasis (+) or softening (−)
//   * Balance  – tilts the low/high transient enhancement
//   * Response – length of the emphasised attack portion
// Detection is "fast envelope over slow envelope" (in dB), i.e. it reacts to
// changes in level, not to absolute level, so it is independent of input gain.
// All shelves are TPT state-variable filters: zero amounts are bit-exact identity.
//
// Also contains the LF tightener used by the TIGHT maximizer mode: a dynamic low
// shelf that briefly reduces bass bloom on low-frequency peaks.
#pragma once
#include "Common.h"
#include "Filters.h"
#include "EngineParams.h"

namespace mdsp
{
struct EnvelopeFollower
{
    double env = 0, att = 0, rel = 0;
    void set (double attackSec, double releaseSec, double fs) noexcept { att = tauToCoef (attackSec, fs); rel = tauToCoef (releaseSec, fs); }
    inline double process (double x) noexcept
    {
        const double c = x > env ? att : rel;
        env = x + c * (env - x) + kAntiDenormal;
        return env;
    }
};

class TransientEngine
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;
    void process (double* L, double* R, int n) noexcept;
    /** Detection look-ahead (samples): gains are computed ~1 ms ahead of the audio they are
        applied to, so the very first cycle of an attack is shaped too. */
    int getLatency() const noexcept { return lookahead; }

    /** UI: max transient boost (dB) applied since last call, low / high. */
    float takeLowBoost() noexcept { return lowBoost.exchange (0.0f); }
    float takeHighBoost() noexcept { return highBoost.exchange (0.0f); }

private:
    double fs = 48000;
    Biquad detLp[2], detHp[2];
    DynamicShelf lowShelf[2], highShelf[2];
    EnvelopeFollower lowFast, lowSlow, highFast, highSlow, fullFast, fullSlow;
    LinearSmoother loAmt, hiAmt, fullAmt;
    double lowGainDb = 0, highGainDb = 0, fullGainDb = 0, gainSmooth = 0;
    // short RMS pre-detectors: the envelope followers see level, not individual waveform peaks,
    // so steady noise-like material (cymbal wash, reverb) does not read as "transient"
    double msLow = 0, msHigh = 0, msFull = 0, msLowC = 0, msHighC = 0, msFullC = 0;
    double curLoFreq = -1, curHiFreq = -1, curResponse = -1;
    bool idle = true;
    int lookahead = 48;
    DelayLine delay[2];
    std::atomic<float> lowBoost { 0.0f }, highBoost { 0.0f };
};

class LfTightener
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setEnabled (bool e) noexcept { amount.setTarget (e ? 1.0 : 0.0); }
    void process (double* L, double* R, int n) noexcept;
private:
    double fs = 48000;
    Biquad det;
    DynamicShelf shelf[2];
    EnvelopeFollower fast, slow;
    LinearSmoother amount;
    double cutDb = 0, cutSmooth = 0;
};

} // namespace mdsp
