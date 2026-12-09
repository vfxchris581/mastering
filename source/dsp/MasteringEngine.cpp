#include "MasteringEngine.h"

namespace mdsp
{
// ------------------------------------------------------------------------------------
// Mode definitions. Each mode changes several independent mechanisms, not just
// a time constant:
//   CLEAR  – longest S-curve attack, soft knee, slow program-dependent release with a
//            strong LF release floor, no clipping, no saturation. Most transparent.
//   TIGHT  – shorter attack, small knee, faster release, LF tightener (dynamic low
//            shelf on bass bloom), a little constant clip allowance, light even-order
//            saturation: controlled, dense low end.
//   PUNCHY – short attack with *transient-selective* clip allowance: only fast peaks
//            are handed to the oversampled soft clipper, so the limiter does not duck
//            the body that follows a drum hit. Sustained material is limited cleanly.
//   LOUD   – shortest attack, fast release, permanent clip allowance plus transient
//            allowance, stronger level-referenced saturation: maximum density.
// ------------------------------------------------------------------------------------
LimiterConfig limiterConfigForMode (LimiterMode m) noexcept
{
    LimiterConfig c;
    switch (m)
    {
        case LimiterMode::clear:  c = { 4.5, 1.5, 60.0, 500.0, 1000.0, 90.0, 0.0, 0.0 }; break;
        case LimiterMode::tight:  c = { 2.0, 0.5, 25.0, 200.0,  600.0, 55.0, 0.3, 0.4 }; break;
        case LimiterMode::punchy: c = { 1.5, 0.0, 45.0, 400.0,  800.0, 70.0, 0.0, 4.0 }; break;
        case LimiterMode::loud:   c = { 0.7, 0.0,  8.0, 120.0,  400.0, 40.0, 1.5, 2.0 }; break;
    }
    return c;
}

double saturationBiasForMode (LimiterMode m) noexcept
{
    switch (m)
    {
        case LimiterMode::clear:  return 0.0;
        case LimiterMode::tight:  return 0.10;
        case LimiterMode::punchy: return 0.05;
        case LimiterMode::loud:   return 0.20;
    }
    return 0.0;
}

static double modeSaturationBase (LimiterMode m) noexcept
{
    return m == LimiterMode::loud ? 0.35 : (m == LimiterMode::tight ? 0.10 : 0.0);
}
static double modeDriveOffset (LimiterMode m) noexcept
{
    return m == LimiterMode::loud ? 0.25 : 0.0;
}

static LimiterConfig safetyConfig() noexcept
{
    return { 1.0, 0.0, 8.0, 40.0, 100.0, 25.0, 0.0, 0.0 };
}

// ------------------------------------------------------------------------------------

void MasteringEngine::prepare (double sampleRate, int maxBlockSize)
{
    fs = sampleRate;
    maxBlock = std::max (16, maxBlockSize);
    osFactor = fs <= 50000.0 ? 8 : (fs <= 100000.0 ? 4 : 2);

    comp.prepare (fs);
    transient.prepare (fs);
    tightener.prepare (fs);
    os1.prepare (osFactor, maxBlock);
    os2.prepare (osFactor, maxBlock);
    saturator.prepare (fs * osFactor);
    limiter.prepare (fs, kLookaheadMs);
    safety.prepare (fs, kSafetyLookaheadMs);
    safety.setConfig (safetyConfig());
    dither.prepare (fs);
    inMeters.prepare (fs); outMeters.prepare (fs);
    inLoud.prepare (fs);   outLoud.prepare (fs);

    osLatency = os1.getLatencyBaseSamples();
    maxLatency = transient.getLatency() + osLatency + limiter.getLatency() + osLatency + safety.getLatency();
    totalLatency = maxLatency;

    for (int c = 0; c < 2; ++c)
    {
        maxDryDelay[c].prepare (maxLatency);    maxDryDelay[c].setDelay (maxLatency);
        os1Delay[c].prepare (osLatency);        os1Delay[c].setDelay (osLatency);
        os2Delay[c].prepare (osLatency);        os2Delay[c].setDelay (osLatency);
        globalDryDelay[c].prepare (totalLatency); globalDryDelay[c].setDelay (totalLatency);
    }
    for (int c = 0; c < 4; ++c)
    {
        cgShelf[c].setCoefs (BiquadCoefs::kWeightShelf (fs));
        cgHp[c].setCoefs (BiquadCoefs::kWeightHighPass (fs));
    }
    cgCoef = tauToCoef (3.0, fs);
    cgSmooth = tauToCoef (0.4, fs);

    for (auto* v : { &dryL, &dryR, &tmpL, &tmpR, &tmp2L, &tmp2R, &allow, &ceilBuf, &ceilAligned })
        v->assign ((size_t) maxBlock, 0.0);

    limInGain.reset (fs, 0.02, dbToGain (P.limInputDb));
    ceilSmooth.reset (fs, 0.05, P.limCeilingDb);
    const double fade = 0.02;
    compFader.reset (fs, fade, P.compEnabled);
    limFader.reset (fs, fade, P.limEnabled);
    globalFader.reset (fs, fade, ! P.globalBypass);
    os1Fader.reset (fs, fade, false);
    os2Fader.reset (fs, fade, false);
    diffFader.reset (fs, fade, P.difference);
    cgFader.reset (fs, 0.05, P.constantGain);
    for (auto& s : soloW) s.reset (fs, 0.02, 0.0);
    soloW[0].snap (1.0); soloW[3].snap (1.0);

    appliedAmount = -1; appliedTp = -1;
    applyModeConfig();
    setParams (P);
    limInGain.snap (limInGain.getTarget());
    reset();
}

void MasteringEngine::reset() noexcept
{
    comp.reset(); transient.reset(); tightener.reset(); saturator.reset();
    limiter.reset(); safety.reset(); os1.reset(); os2.reset(); dither.reset();
    for (int c = 0; c < 2; ++c)
    {
        maxDryDelay[c].clear(); os1Delay[c].clear(); os2Delay[c].clear(); globalDryDelay[c].clear();
    }
    for (int c = 0; c < 4; ++c) { cgShelf[c].reset(); cgHp[c].reset(); }
    cgInE = cgOutE = 0; cgGainDb = 0;
    std::fill (std::begin (allowRing), std::end (allowRing), 0.0); allowPos = 0;
    std::fill (std::begin (ceilRing), std::end (ceilRing), P.limCeilingDb);
    // a reset starts from the current parameter state without transitions
    for (auto* f : { &compFader, &limFader, &globalFader, &os1Fader, &os2Fader, &diffFader, &cgFader }) f->snapToTarget();
    limInGain.snapToTarget();
    ceilSmooth.snapToTarget();
    for (auto& s : soloW) s.snapToTarget();
    inMeters.reset(); outMeters.reset();
    inLoud.reset(); outLoud.reset();
}

void MasteringEngine::applyModeConfig() noexcept
{
    appliedMode = P.limMode;
    appliedAmount = P.limiterAmountPct;
    limiter.setConfig (limiterConfigForMode (P.limMode));
    limiter.setExtraAllowanceDb ((1.0 - clampv (P.limiterAmountPct, 0.0, 100.0) * 0.01) * 2.5);
}

void MasteringEngine::setParams (const EngineParams& p) noexcept
{
    P = p;
    comp.setParams (p);
    transient.setParams (p);
    tightener.setEnabled (p.limMode == LimiterMode::tight);
    if (p.limMode != appliedMode || p.limiterAmountPct != appliedAmount) applyModeConfig();

    const double ceilLin = dbToGain (clampv (p.limCeilingDb, -24.0, 0.0));
    const double sat = clampv (p.saturationPct * 0.01 + modeSaturationBase (p.limMode), 0.0, 1.0);
    const double drv = clampv (p.drivePct * 0.01 + modeDriveOffset (p.limMode), 0.0, 1.0);
    saturator.setParams (ceilLin, drv, saturationBiasForMode (p.limMode), sat);
    os1Fader.setEngaged (sat > 0.0);

    const auto cfg = limiterConfigForMode (p.limMode);
    const double extra = (1.0 - clampv (p.limiterAmountPct, 0.0, 100.0) * 0.01) * 2.5;
    os2Fader.setEngaged (cfg.allowBaseDb + cfg.allowTransientDb + extra > 0.0);

    limiter.setCeilingDb (clampv (p.limCeilingDb, -24.0, 0.0));
    limiter.setTruePeak (p.truePeak);
    safety.setCeilingDb (clampv (p.limCeilingDb, -24.0, 0.0));
    safety.setTruePeak (p.truePeak);
    limInGain.setTarget (dbToGain (clampv (p.limInputDb, -24.0, 36.0)));
    ceilSmooth.setTarget (clampv (p.limCeilingDb, -24.0, 0.0));

    dither.setMode (p.ditherBits, p.noiseShape);

    compFader.setEngaged (p.compEnabled);
    limFader.setEngaged (p.limEnabled);
    globalFader.setEngaged (! p.globalBypass);
    diffFader.setEngaged (p.difference);
    cgFader.setEngaged (p.constantGain);

    double w[4] = { 1, 0, 0, 1 };
    switch (p.solo)
    {
        case MonitorSolo::off:   break;
        case MonitorSolo::mid:   w[0] = 0.5; w[1] = 0.5;  w[2] = 0.5; w[3] = 0.5;  break;
        case MonitorSolo::side:  w[0] = 0.5; w[1] = -0.5; w[2] = 0.5; w[3] = -0.5; break;
        case MonitorSolo::left:  w[0] = 1.0; w[1] = 0.0;  w[2] = 1.0; w[3] = 0.0;  break;
        case MonitorSolo::right: w[0] = 0.0; w[1] = 1.0;  w[2] = 0.0; w[3] = 1.0;  break;
    }
    for (int k = 0; k < 4; ++k) soloW[k].setTarget (w[k]);
}

void MasteringEngine::process (double* L, double* R, int numSamples) noexcept
{
    ScopedNoDenormals noDenormals;
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (maxBlock, numSamples - done);
        processChunk (L + done, R + done, n);
        done += n;
    }
}

void MasteringEngine::runMaximizer (double* L, double* R, int n) noexcept
{
    // latency-matched dry path for the maximizer bypass
    for (int i = 0; i < n; ++i)
    {
        tmp2L[(size_t) i] = maxDryDelay[0].process (L[i]);
        tmp2R[(size_t) i] = maxDryDelay[1].process (R[i]);
    }
    double* bypL = tmp2L.data(); double* bypR = tmp2R.data();

    // input gain
    for (int i = 0; i < n; ++i) { const double g = limInGain.next(); L[i] *= g; R[i] *= g; }

    transient.process (L, R, n);
    tightener.process (L, R, n);

    // ---- OS block 1: saturation ----
    {
        os1.up (L, R, n);
        saturator.process (os1.osL(), os1.osR(), n * osFactor);
        os1.down (tmpL.data(), tmpR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const double dl = os1Delay[0].process (L[i]), dr = os1Delay[1].process (R[i]);
            const double w = os1Fader.next();
            L[i] = dl + w * (tmpL[(size_t) i] - dl);
            R[i] = dr + w * (tmpR[(size_t) i] - dr);
        }
    }

    // ---- main limiter (per-sample smoothed ceiling) ----
    for (int i = 0; i < n; ++i) ceilBuf[(size_t) i] = ceilSmooth.next();
    limiter.process (L, R, n, ceilBuf.data(), allow.data(), ceilAligned.data());

    // ---- OS block 2: transient-aware soft clipper ----
    {
        os2.up (L, R, n);
        double* oL = os2.osL(); double* oR = os2.osR();
        double maxRatio = 1.0;
        // align the allowance envelope with the up-sampler's latency (conservative max-hold)
        const int upDelay = std::max (0, osLatency / 2 - 1);
        for (int i = 0; i < n; ++i)
        {
            // conservative alignment: the largest allowance and the highest ceiling of the
            // samples that may overlap this one after the up-sampler's latency
            allowRing[allowPos] = allow[(size_t) i];
            ceilRing[allowPos] = ceilAligned[(size_t) i];
            double a = 0.0, cdb = -100.0;
            for (int k = 0; k < 4; ++k)
            {
                const int idx = (allowPos - upDelay - k + kAllowRing) % kAllowRing;
                a = std::max (a, allowRing[idx]);
                cdb = std::max (cdb, ceilRing[idx]);
            }
            allowPos = (allowPos + 1) % kAllowRing;
            const double c = dbToGain (cdb);
            const double m = c * dbToGain (a);
            for (int k = 0; k < osFactor; ++k)
            {
                const int idx = i * osFactor + k;
                // stereo-linked: clip the dominant channel, apply the same gain to both
                const double xl = oL[idx], xr = oR[idx];
                const double xd = std::max (std::abs (xl), std::abs (xr));
                const double yd = SoftClipper::process (xd, c, m);
                if (yd != xd && yd > 0.0)
                {
                    const double g = yd / xd;
                    maxRatio = std::max (maxRatio, 1.0 / g);
                    oL[idx] = xl * g; oR[idx] = xr * g;
                }
            }
        }
        os2.down (tmpL.data(), tmpR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const double dl = os2Delay[0].process (L[i]), dr = os2Delay[1].process (R[i]);
            const double w = os2Fader.next();
            L[i] = dl + w * (tmpL[(size_t) i] - dl);
            R[i] = dr + w * (tmpR[(size_t) i] - dr);
        }
        if (! os2Fader.isFullyBypassed()) atomicMax (clipMeter, (float) gainToDb (maxRatio, 0.0));
    }

    // ---- true-peak safety ----
    safety.process (L, R, n, ceilBuf.data());

    // ---- module bypass cross-fade ----
    for (int i = 0; i < n; ++i)
    {
        const double w = limFader.next();
        L[i] = bypL[i] + w * (L[i] - bypL[i]);
        R[i] = bypR[i] + w * (R[i] - bypR[i]);
    }
}

void MasteringEngine::processChunk (double* L, double* R, int n) noexcept
{
    std::copy (L, L + n, dryL.begin());
    std::copy (R, R + n, dryR.begin());
    inMeters.process (dryL.data(), dryR.data(), n);
    inLoud.process (dryL.data(), dryR.data(), n);

    // ---- Module A: compressor (zero latency, always running for seamless bypass) ----
    std::copy (L, L + n, tmpL.begin());
    std::copy (R, R + n, tmpR.begin());
    comp.process (tmpL.data(), tmpR.data(), n);
    for (int i = 0; i < n; ++i)
    {
        const double w = compFader.next();
        L[i] += w * (tmpL[(size_t) i] - L[i]);
        R[i] += w * (tmpR[(size_t) i] - R[i]);
    }

    // ---- Module B: maximizer ----
    runMaximizer (L, R, n);

    // ---- final word length ----
    dither.process (L, R, n);

    outMeters.process (L, R, n);
    outLoud.process (L, R, n);

    if (! monitoringEnabled) return;

    // ---- monitoring section ----
    for (int i = 0; i < n; ++i)
    {
        const double dl = globalDryDelay[0].process (dryL[(size_t) i]);
        const double dr = globalDryDelay[1].process (dryR[(size_t) i]);

        // loudness-matched gain (K-weighted, 3 s) – measured continuously
        const double kdl = cgHp[0].process (cgShelf[0].process (dl)), kdr = cgHp[1].process (cgShelf[1].process (dr));
        const double kol = cgHp[2].process (cgShelf[2].process (L[i])), kor = cgHp[3].process (cgShelf[3].process (R[i]));
        const double ein = kdl * kdl + kdr * kdr, eout = kol * kol + kor * kor;
        cgInE = ein + cgCoef * (cgInE - ein);
        cgOutE = eout + cgCoef * (cgOutE - eout);
        if (cgInE > 1.0e-8 && cgOutE > 1.0e-10) // freeze in silence
        {
            const double tgt = clampv (10.0 * std::log10 (cgInE / cgOutE), -40.0, 12.0);
            cgGainDb = tgt + cgSmooth * (cgGainDb - tgt);
        }
        const double cgw = cgFader.next();
        const double g = dbToGain (cgGainDb * cgw);
        double pl = L[i] * g, pr = R[i] * g;

        // difference: what the processing added/removed (level-matched if constant gain is on)
        const double dw = diffFader.next();
        pl += dw * ((pl - dl) - pl);
        pr += dw * ((pr - dr) - pr);

        // global bypass / A-B (latency compensated)
        const double gw = globalFader.next();
        double ol = dl + gw * (pl - dl);
        double orr = dr + gw * (pr - dr);

        // solo matrix
        const double w0 = soloW[0].next(), w1 = soloW[1].next(), w2 = soloW[2].next(), w3 = soloW[3].next();
        L[i] = w0 * ol + w1 * orr;
        R[i] = w2 * ol + w3 * orr;
    }
    cgOut.store ((float) (P.constantGain ? cgGainDb : 0.0), std::memory_order_relaxed);
}

} // namespace mdsp
