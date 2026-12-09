#include "TransientEngine.h"
#include "Meters.h"

namespace mdsp
{
static inline double ratioDb (double fast, double slow) noexcept
{
    return 20.0 * std::log10 ((fast + 1.0e-9) / (slow + 1.0e-9));
}

void TransientEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    for (int c = 0; c < 2; ++c)
    {
        lowShelf[c].prepare (fs, DynamicShelf::Type::low, 120.0, 0.7071);
        highShelf[c].prepare (fs, DynamicShelf::Type::high, 4000.0, 0.7071);
    }
    loAmt.reset (fs, 0.03, 0.0); hiAmt.reset (fs, 0.03, 0.0); fullAmt.reset (fs, 0.03, 0.0);
    gainSmooth = tauToCoef (0.0005, fs);
    msLowC = tauToCoef (0.004, fs);
    msHighC = tauToCoef (0.0005, fs);
    msFullC = tauToCoef (0.001, fs);
    lookahead = (int) std::lround (0.001 * fs);
    for (auto& dl : delay) { dl.prepare (lookahead); dl.setDelay (lookahead); }
    curLoFreq = curHiFreq = curResponse = -1;
    reset();
}

void TransientEngine::reset() noexcept
{
    for (int c = 0; c < 2; ++c) { detLp[c].reset(); detHp[c].reset(); lowShelf[c].reset(); highShelf[c].reset(); }
    lowFast.env = lowSlow.env = highFast.env = highSlow.env = fullFast.env = fullSlow.env = 0;
    lowGainDb = highGainDb = fullGainDb = 0;
    msLow = msHigh = msFull = 0;
    for (auto& dl : delay) dl.clear();
    loAmt.snapToTarget(); hiAmt.snapToTarget(); fullAmt.snapToTarget();
}

void TransientEngine::setParams (const EngineParams& p) noexcept
{
    const double bal = clampv (p.balancePct, -100.0, 100.0) * 0.01;
    const double lowW = bal > 0.0 ? 1.0 - bal : 1.0;
    const double highW = bal < 0.0 ? 1.0 + bal : 1.0;
    const double tr = clampv (p.transientsPct, -100.0, 100.0) * 0.01;
    // Global "Transients" control adds to the band amounts when positive and is applied
    // full-band (softening) when negative.
    const double boost = tr > 0.0 ? tr * 0.5 : 0.0;
    loAmt.setTarget (clampv (p.loPunchPct * 0.01 + boost, 0.0, 1.5) * lowW);
    hiAmt.setTarget (clampv (p.detailPct * 0.01 + boost, 0.0, 1.5) * highW);
    fullAmt.setTarget (tr);

    if (p.loPunchFreqHz != curLoFreq)
    {
        curLoFreq = clampv (p.loPunchFreqHz, 30.0, 400.0);
        for (int c = 0; c < 2; ++c)
        {
            lowShelf[c].setFrequency (curLoFreq);
            detLp[c].setCoefs (BiquadCoefs::lowPass (fs, curLoFreq * 1.25, 0.7071));
        }
    }
    if (p.detailFreqHz != curHiFreq)
    {
        curHiFreq = clampv (p.detailFreqHz, 1000.0, 16000.0);
        for (int c = 0; c < 2; ++c)
        {
            highShelf[c].setFrequency (curHiFreq);
            detHp[c].setCoefs (BiquadCoefs::highPass (fs, curHiFreq * 0.8, 0.7071));
        }
    }
    if (p.transientResponsePct != curResponse)
    {
        curResponse = clampv (p.transientResponsePct, 0.0, 100.0);
        const double r = curResponse * 0.01;
        // fast envelopes: attack short, release defines how long the "attack" is emphasised
        lowFast.set  (0.0010 + 0.0020 * r, 0.020 + 0.080 * r, fs);
        lowSlow.set  (0.020 + 0.030 * r,   0.200 + 0.200 * r, fs);
        // high band & full band: attack-only detectors – both followers share a release that is
        // faster than typical decays, so their ratio exceeds 0 dB only while the level is rising
        highFast.set (0.0001 + 0.0004 * r, 0.006 + 0.014 * r, fs);
        highSlow.set (0.002 + 0.006 * r,   0.006 + 0.014 * r, fs);
        fullFast.set (0.0003 + 0.0010 * r, 0.015 + 0.045 * r, fs);
        fullSlow.set (0.012 + 0.028 * r,   0.015 + 0.045 * r, fs);
    }
    idle = loAmt.getTarget() == 0.0 && hiAmt.getTarget() == 0.0 && fullAmt.getTarget() == 0.0;
}

void TransientEngine::process (double* L, double* R, int n) noexcept
{
    float pkLow = 0.0f, pkHigh = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const double inL = L[i], inR = R[i];
        // band detectors (stereo max) run on the undelayed input = look-ahead
        const double bl0 = detLp[0].process (inL), bl1 = detLp[1].process (inR);
        const double bh0 = detHp[0].process (inL), bh1 = detHp[1].process (inR);
        const double el = std::max (bl0 * bl0, bl1 * bl1), eh = std::max (bh0 * bh0, bh1 * bh1), ef = std::max (inL * inL, inR * inR);
        msLow  = el + msLowC  * (msLow  - el);
        msHigh = eh + msHighC * (msHigh - eh);
        msFull = ef + msFullC * (msFull - ef);
        const double dl = std::sqrt (msLow), dh = std::sqrt (msHigh), df = std::sqrt (msFull);
        const double l = delay[0].process (inL), r = delay[1].process (inR);
        const double tLow  = clampv (ratioDb (lowFast.process (dl),  lowSlow.process (dl)),  0.0, 12.0);
        const double tHigh = clampv (ratioDb (highFast.process (dh), highSlow.process (dh)), 0.0, 12.0);
        const double tFull = clampv (ratioDb (fullFast.process (df), fullSlow.process (df)), 0.0, 12.0);

        const double la = loAmt.next(), ha = hiAmt.next(), fa = fullAmt.next();
        if (idle && la == 0.0 && ha == 0.0 && fa == 0.0)
        {
            lowGainDb = highGainDb = fullGainDb = 0.0;
            // keep shelf states tracking the signal so re-engaging is seamless
            lowShelf[0].process (l, 1.0); lowShelf[1].process (r, 1.0);
            highShelf[0].process (l, 1.0); highShelf[1].process (r, 1.0);
            L[i] = l; R[i] = r;
            continue;
        }
        // map transient excess to shelf boost: up to ~+7.5 dB at 100 %, LoPunch/Detail up to 150 %
        const double tgtLow  = std::min (9.0, la * tLow * 0.65);
        const double tgtHigh = std::min (9.0, ha * tHigh * 0.65);
        const double tgtFull = fa < 0.0 ? std::max (-8.0, fa * tFull * 0.8) : 0.0;
        lowGainDb  = tgtLow  + gainSmooth * (lowGainDb  - tgtLow);
        highGainDb = tgtHigh + gainSmooth * (highGainDb - tgtHigh);
        fullGainDb = tgtFull + gainSmooth * (fullGainDb - tgtFull);

        const double gl = dbToGain (lowGainDb), gh = dbToGain (highGainDb), gf = dbToGain (fullGainDb);
        double ol = lowShelf[0].process (l, gl), orr = lowShelf[1].process (r, gl);
        ol  = highShelf[0].process (ol, gh);
        orr = highShelf[1].process (orr, gh);
        L[i] = ol * gf;
        R[i] = orr * gf;
        pkLow = std::max (pkLow, (float) lowGainDb);
        pkHigh = std::max (pkHigh, (float) highGainDb);
    }
    atomicMax (lowBoost, pkLow);
    atomicMax (highBoost, pkHigh);
}

// ------------------------------------------------------------------------------------

void LfTightener::prepare (double sampleRate)
{
    fs = sampleRate;
    det.setCoefs (BiquadCoefs::lowPass (fs, 150.0, 0.7071));
    for (auto& s : shelf) s.prepare (fs, DynamicShelf::Type::low, 100.0, 0.7071);
    fast.set (0.002, 0.060, fs);
    slow.set (0.080, 0.400, fs);
    amount.reset (fs, 0.05, 0.0);
    cutSmooth = tauToCoef (0.003, fs);
    reset();
}

void LfTightener::reset() noexcept
{
    det.reset(); for (auto& s : shelf) s.reset();
    fast.env = slow.env = 0; cutDb = 0;
    amount.snapToTarget();
}

void LfTightener::process (double* L, double* R, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        const double l = L[i], r = R[i];
        const double d = std::abs (det.process (0.5 * (l + r)));
        const double excess = ratioDb (fast.process (d), slow.process (d)) - 1.0;
        const double a = amount.next();
        const double tgt = a > 0.0 ? -std::min (3.0, std::max (0.0, excess) * 0.5) * a : 0.0;
        cutDb = tgt + cutSmooth * (cutDb - tgt);
        const double g = (a == 0.0 && std::abs (cutDb) < 1.0e-9) ? 1.0 : dbToGain (cutDb);
        L[i] = shelf[0].process (l, g);
        R[i] = shelf[1].process (r, g);
    }
}

} // namespace mdsp
