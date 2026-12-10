#include "BusCompressor.h"
#include "Meters.h" // atomicMax

namespace mdsp
{
double BusCompressor::staticGr (double levelDb, double thrDb, double r) noexcept
{
    return computeGr (levelDb, thrDb, 1.0 - 1.0 / r, kneeWidthDb (r));
}

double BusCompressor::autoGainDb (double thrDb, double r) noexcept
{
    // compensates half of the static reduction a 0 dBFS peak would receive – a conservative,
    // level-independent estimate that keeps A/B comparisons roughly loudness neutral
    return 0.5 * staticGr (0.0, thrDb, r);
}

void BusCompressor::prepare (double sampleRate)
{
    fs = sampleRate;
    autoFastRel = tauToCoef (0.10, fs);
    autoSlowAtt = tauToCoef (0.80, fs);
    autoSlowRel = tauToCoef (1.20, fs);
    thr.reset (fs, 0.02, P.compThresholdDb);
    makeup.reset (fs, 0.02, 1.0);
    mix.reset (fs, 0.02, 1.0);
    link.reset (fs, 0.02, 1.0);
    slopeS.reset (fs, 0.03, 0.5);
    kneeS.reset (fs, 0.03, 10.0);
    lastHpf = lastLpf = -1;
    setParams (P);
    reset();
}

void BusCompressor::reset() noexcept
{
    for (int c = 0; c < 2; ++c) { hpf[c].reset(); lpf[c].reset(); envFast[c] = grSlow[c] = 0; lastGr[c] = 0; }
    thr.snapToTarget(); makeup.snapToTarget(); mix.snapToTarget(); link.snapToTarget();
    slopeS.snapToTarget(); kneeS.snapToTarget();
}

void BusCompressor::setParams (const EngineParams& p) noexcept
{
    P = p;
    ratio = BusCompSteps::ratios[clampv (p.compRatioIndex, 0, BusCompSteps::kNumRatios - 1)];
    const double attMs = BusCompSteps::attacksMs[clampv (p.compAttackIndex, 0, BusCompSteps::kNumAttacks - 1)];
    const int ri = clampv (p.compReleaseIndex, 0, BusCompSteps::kNumReleases - 1);
    autoRel = ri == BusCompSteps::kAutoRelease;
    attCoef = tauToCoef (attMs * 0.001, fs);
    relCoef = tauToCoef (autoRel ? 0.1 : BusCompSteps::releasesSec[ri], fs);

    thr.setTarget (clampv (p.compThresholdDb, -60.0, 0.0));
    slopeS.setTarget (1.0 - 1.0 / ratio);
    kneeS.setTarget (kneeWidthDb (ratio));
    const double mk = clampv (p.compMakeupDb, -24.0, 30.0) + (p.compAutoGain ? autoGainDb (p.compThresholdDb, ratio) : 0.0);
    makeup.setTarget (dbToGain (mk));
    mix.setTarget (clampv (p.compMixPct, 0.0, 100.0) * 0.01);
    link.setTarget (clampv (p.compLinkPct, 0.0, 100.0) * 0.01);

    hpfOn = p.compScHpfHz > 20.5;
    lpfOn = p.compScLpfHz < 19999.0;
    if (hpfOn && std::abs (p.compScHpfHz - lastHpf) > 1e-6)
    {
        for (auto& f : hpf) f.setCoefs (BiquadCoefs::highPass (fs, p.compScHpfHz, 0.7071));
        lastHpf = p.compScHpfHz;
    }
    if (lpfOn && std::abs (p.compScLpfHz - lastLpf) > 1e-6)
    {
        for (auto& f : lpf) f.setCoefs (BiquadCoefs::lowPass (fs, p.compScLpfHz, 0.7071));
        lastLpf = p.compScLpfHz;
    }
}

void BusCompressor::process (double* L, double* R, int n, const double* keyL, const double* keyR) noexcept
{
    const bool ext = P.compExternalSc && keyL != nullptr && keyR != nullptr;
    float pk[2] = { 0, 0 };
    for (int i = 0; i < n; ++i)
    {
        const double l = L[i], r = R[i];
        double sl = ext ? keyL[i] : l, sr = ext ? keyR[i] : r;
        if (hpfOn) { sl = hpf[0].process (sl); sr = hpf[1].process (sr); }
        if (lpfOn) { sl = lpf[0].process (sl); sr = lpf[1].process (sr); }

        // stereo link: per-channel rectified level blended towards the linked (larger) level
        const double al = std::abs (sl), ar = std::abs (sr), mx = std::max (al, ar);
        const double lk = link.next();
        const double d[2] = { al + lk * (mx - al), ar + lk * (mx - ar) };

        const double T = thr.next(), slope = slopeS.next(), knee = kneeS.next();
        double gr[2];
        for (int c = 0; c < 2; ++c)
        {
            // RC peak detector on the rectified voltage (attack charge / release discharge)
            double& e = envFast[c];
            e = d[c] > e ? d[c] + attCoef * (e - d[c]) : e * (autoRel ? autoFastRel : relCoef);
            const double env = e + kAntiDenormal;
            gr[c] = env > 1.0e-7 ? computeGr (20.0 * std::log10 (env), T, slope, knee) : 0.0;
            if (autoRel)
            {
                // slow branch: gain-reduction memory that only builds up under sustained compression
                double& s = grSlow[c];
                s = gr[c] > s ? gr[c] + autoSlowAtt * (s - gr[c]) : s * autoSlowRel;
                gr[c] = std::max (gr[c], s);
            }
        }
        // with 100 % link both detectors see the same level; equalise exactly to avoid
        // any rounding difference between channels
        if (lk >= 1.0) gr[0] = gr[1] = std::max (gr[0], gr[1]);

        const double mk = makeup.next(), w = mix.next();
        const double gl = (gr[0] > 0.0 ? dbToGain (-gr[0]) : 1.0) * mk;
        const double grr = (gr[1] > 0.0 ? dbToGain (-gr[1]) : 1.0) * mk;
        L[i] = l + w * (l * gl - l);
        R[i] = r + w * (r * grr - r);
        lastGr[0] = gr[0]; lastGr[1] = gr[1];
        pk[0] = std::max (pk[0], (float) gr[0]);
        pk[1] = std::max (pk[1], (float) gr[1]);
    }
    atomicMax (grMeter[0], pk[0]);
    atomicMax (grMeter[1], pk[1]);
}

} // namespace mdsp
