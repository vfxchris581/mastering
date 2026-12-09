#include "Compressor.h"
#include "Meters.h" // atomicMax

namespace mdsp
{
void Compressor::prepare (double sampleRate)
{
    fs = sampleRate;
    rmsCoef = tauToCoef (0.004, fs);       // 4 ms mean-square window: smooth, low ripple, still fast
    avgCoef = tauToCoef (1.5, fs);          // GR average used for program-dependent release
    autoMakeupCoef = tauToCoef (3.0, fs);   // auto makeup follows average GR slowly
    const double ramp = 0.02;
    inGain.reset (fs, ramp, 1.0); makeup.reset (fs, ramp, 1.0); mix.reset (fs, ramp, 1.0);
    thr.reset (fs, ramp, P.compThresholdDb); ratio.reset (fs, ramp, P.compRatio); knee.reset (fs, ramp, P.compKneeDb);
    link.reset (fs, ramp, 1.0); width.reset (fs, ramp, 1.0); sideOff.reset (fs, ramp, 0.0);
    lastHpf = lastLpf = -1;
    setParams (P);
    inGain.snap (inGain.getTarget()); makeup.snap (makeup.getTarget()); mix.snap (mix.getTarget());
    thr.snap (thr.getTarget()); ratio.snap (ratio.getTarget()); knee.snap (knee.getTarget());
    link.snap (link.getTarget()); width.snap (width.getTarget()); sideOff.snap (sideOff.getTarget());
    reset();
}

void Compressor::reset() noexcept
{
    for (int c = 0; c < 2; ++c) { hpf[c].reset(); lpf[c].reset(); }
    msA = msB = 0;
    for (auto* s : { &inGain, &makeup, &mix, &thr, &ratio, &knee, &link, &width, &sideOff }) s->snapToTarget();
    y1A = yA = avgA = y1B = yB = avgB = 0;
    autoMakeupDb = 0;
}

void Compressor::setParams (const EngineParams& p) noexcept
{
    P = p;
    inGain.setTarget (dbToGain (p.compInputDb));
    makeup.setTarget (dbToGain (p.compMakeupDb));
    mix.setTarget (clampv (p.compMixPct, 0.0, 100.0) * 0.01);
    thr.setTarget (p.compThresholdDb);
    ratio.setTarget (clampv (p.compRatio, 1.0, 20.0));
    knee.setTarget (clampv (p.compKneeDb, 0.0, 24.0));
    link.setTarget (p.compStereoMode == CompStereoMode::midSide ? clampv (p.compMsLinkPct, 0.0, 100.0) * 0.01 : 1.0);
    width.setTarget (clampv (p.compGrWidthPct, 0.0, 200.0) * 0.01);
    sideOff.setTarget (p.compStereoMode == CompStereoMode::midSide ? p.compSideThresholdOffsetDb : 0.0);

    attCoef = tauToCoef (clampv (p.compAttackMs, 0.05, 500.0) * 0.001, fs);
    const double rel = clampv (p.compReleaseMs, 5.0, 5000.0) * 0.001;
    relCoef = tauToCoef (rel, fs);
    relFastCoef = tauToCoef (rel * 0.35, fs);
    relSlowCoef = tauToCoef (rel * 1.6, fs);

    hpfOn = p.compScHpfHz > 20.5;
    lpfOn = p.compScLpfHz < 19999.0;
    if (hpfOn && p.compScHpfHz != lastHpf)
    {
        for (auto& f : hpf) f.setCoefs (BiquadCoefs::highPass (fs, p.compScHpfHz, 0.7071));
        lastHpf = p.compScHpfHz;
    }
    if (lpfOn && p.compScLpfHz != lastLpf)
    {
        for (auto& f : lpf) f.setCoefs (BiquadCoefs::lowPass (fs, p.compScLpfHz, 0.7071));
        lastLpf = p.compScLpfHz;
    }
}

// Smooth decoupled peak detector in the log (GR) domain with optional program-dependent release.
double Compressor::smoothGr (double target, double& y1, double& yL, double& avg) noexcept
{
    double rc = relCoef;
    if (P.compAutoRelease)
    {
        // Transient GR (well above the running average) recovers fast; sustained GR recovers slowly,
        // which avoids both pumping on dense material and dulled transients on sparse material.
        const double t = clampv ((y1 - avg) / 3.0, 0.0, 1.0);
        rc = relSlowCoef + t * (relFastCoef - relSlowCoef);
    }
    y1 = std::max (target, rc * y1 + (1.0 - rc) * target);
    yL = attCoef * yL + (1.0 - attCoef) * y1;
    avg = avgCoef * avg + (1.0 - avgCoef) * yL;
    return yL;
}

void Compressor::process (double* L, double* R, int n) noexcept
{
    const bool ms = P.compStereoMode == CompStereoMode::midSide;
    float peakGrA = 0.0f, peakGrB = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const double g = inGain.next();
        const double l = L[i] * g, r = R[i] * g;

        // ----- sidechain -----
        double sl = l, sr = r;
        if (hpfOn) { sl = hpf[0].process (sl); sr = hpf[1].process (sr); }
        if (lpfOn) { sl = lpf[0].process (sl); sr = lpf[1].process (sr); }
        double dA, dB;
        if (ms) { dA = 0.5 * (sl + sr); dB = 0.5 * (sl - sr); } // mono content reads the same level as in L/R mode
        else    { dA = sl; dB = sr; }
        msA = dA * dA + rmsCoef * (msA - dA * dA);
        msB = dB * dB + rmsCoef * (msB - dB * dB);
        // RMS -> "sine-peak" equivalent level so that the threshold reads like a peak level for tones
        const double levA = powerToDb (2.0 * msA, -150.0), levB = powerToDb (2.0 * msB, -150.0);

        const double T = thr.next(), Rt = ratio.next(), K = knee.next(), lk = link.next(), w = width.next(), so = sideOff.next();
        double grMid, grSide;
        if (ms)
        {
            const double tA = computeGr (levA, T, Rt, K);
            const double tB = computeGr (levB, T + so, Rt, K);
            const double a = smoothGr (tA, y1A, yA, avgA);
            const double b = smoothGr (tB, y1B, yB, avgB);
            const double mx = std::max (a, b);
            grMid  = a + lk * (mx - a);
            grSide = b + lk * (mx - b);
        }
        else
        {
            const double t = computeGr (std::max (levA, levB), T, Rt, K);
            grMid = grSide = smoothGr (t, y1A, yA, avgA);
            yB = yA;
        }
        grSide *= w; // GR width: <100 % keeps the side (ambience/width) less compressed, >100 % narrows

        double mk = makeup.next();
        if (P.compAutoMakeup)
        {
            autoMakeupDb = autoMakeupCoef * autoMakeupDb + (1.0 - autoMakeupCoef) * grMid;
            mk *= dbToGain (autoMakeupDb);
        }
        const double gM = (grMid  > 0.0 ? dbToGain (-grMid)  : 1.0) * mk;
        const double gS = (grSide > 0.0 ? dbToGain (-grSide) : 1.0) * mk;

        double m, s; lrToMs (l, r, m, s);
        double ol, orr; msToLr (m * gM, s * gS, ol, orr);
        const double wet = mix.next();
        L[i] = l + wet * (ol - l);
        R[i] = r + wet * (orr - r);
        peakGrA = std::max (peakGrA, (float) grMid);
        peakGrB = std::max (peakGrB, (float) grSide);
    }
    atomicMax (grA, peakGrA);
    atomicMax (grB, peakGrB);
}

} // namespace mdsp
