#include "MasteringEngine.h"

namespace mdsp
{
LimiterConfig limiterConfigForCharacter (double character) noexcept
{
    const double c = clampv (character, 0.0, 10.0) / 10.0;
    const double e = c * c * (3.0 - 2.0 * c); // smooth S-mapping
    LimiterConfig cfg;
    cfg.attackMs      = 0.25 + 4.5 * e;       // attack window (S-curve) inside the fixed 5 ms look-ahead
    cfg.kneeDb        = 2.0 * e;              // hard at 0, soft at 10
    cfg.releaseFastMs = 4.0 + 76.0 * c;       // transient recovery
    cfg.releaseSlowMs = 30.0 + 670.0 * e;     // sustained recovery
    cfg.grAverageMs   = 150.0 + 1250.0 * c;   // memory of the program-dependent release
    cfg.lfReleaseMs   = 15.0 + 95.0 * e;      // release floor for bass-dominated material
    cfg.allowBaseDb = 0.0;
    cfg.allowTransientDb = 0.0;
    return cfg;
}

static LimiterConfig protectionConfig() noexcept
{
    return { 1.0, 0.0, 8.0, 40.0, 100.0, 25.0, 0.0, 0.0 };
}

void MasteringEngine::prepare (double sampleRate, int maxBlockSize)
{
    fs = sampleRate;
    maxBlock = std::max (16, maxBlockSize);
    osFactor = fs <= 50000.0 ? 8 : (fs <= 100000.0 ? 4 : 2);

    comp.prepare (fs);
    limiter.prepare (fs, kLookaheadMs);
    safety.prepare (fs, kSafetyLookaheadMs);
    safety.setConfig (protectionConfig());
    os.prepare (osFactor, maxBlock);
    clip.prepare (fs * osFactor);
    dither.prepare (fs);
    inMeters.prepare (fs); outMeters.prepare (fs);
    inLoud.prepare (fs);   outLoud.prepare (fs);

    osLatency = os.getLatencyBaseSamples();
    limLatency = limiter.getLatency();
    totalLatency = limLatency + osLatency + safety.getLatency();
    for (int c = 0; c < 2; ++c)
    {
        limBypassDelay[c].prepare (limLatency);   limBypassDelay[c].setDelay (limLatency);
        clipBypassDelay[c].prepare (osLatency);   clipBypassDelay[c].setDelay (osLatency);
        globalDryDelay[c].prepare (totalLatency); globalDryDelay[c].setDelay (totalLatency);
    }
    for (int c = 0; c < 4; ++c)
    {
        cgShelf[c].setCoefs (BiquadCoefs::kWeightShelf (fs));
        cgHp[c].setCoefs (BiquadCoefs::kWeightHighPass (fs));
    }
    cgCoef = tauToCoef (3.0, fs);
    cgSmooth = tauToCoef (0.4, fs);
    for (auto* v : { &dryL, &dryR, &tmpL, &tmpR, &ceilBuf }) v->assign ((size_t) maxBlock, 0.0);

    inGain.reset (fs, 0.02, 1.0); outGain.reset (fs, 0.02, 1.0); limDrive.reset (fs, 0.02, 1.0);
    ceilSmooth.reset (fs, 0.05, P.limCeilingDb);
    const double fade = 0.02;
    compFader.reset (fs, fade, P.compEnabled);
    limFader.reset (fs, fade, P.limEnabled);
    clipFader.reset (fs, fade, false);
    globalFader.reset (fs, fade, ! P.globalBypass);
    diffFader.reset (fs, fade, P.difference);
    cgFader.reset (fs, 0.05, P.constantGain);
    for (auto& s : soloW) s.reset (fs, 0.02, 0.0);
    appliedCharacter = -1.0;
    setParams (P);
    reset();
}

void MasteringEngine::reset() noexcept
{
    comp.reset(); limiter.reset(); safety.reset(); os.reset(); clip.reset(); dither.reset();
    for (int c = 0; c < 2; ++c) { limBypassDelay[c].clear(); clipBypassDelay[c].clear(); globalDryDelay[c].clear(); }
    for (int c = 0; c < 4; ++c) { cgShelf[c].reset(); cgHp[c].reset(); }
    cgInE = cgOutE = 0; cgGainDb = 0;
    inMeters.reset(); outMeters.reset(); inLoud.reset(); outLoud.reset();
    for (auto* f : { &compFader, &limFader, &clipFader, &globalFader, &diffFader, &cgFader }) f->snapToTarget();
    for (auto* s : { &inGain, &outGain, &limDrive, &ceilSmooth }) s->snapToTarget();
    for (auto& s : soloW) s.snapToTarget();
}

void MasteringEngine::setParams (const EngineParams& p) noexcept
{
    P = p;
    comp.setParams (p);
    if (std::abs (p.limCharacter - appliedCharacter) > 1.0e-6)
    {
        limiter.setConfig (limiterConfigForCharacter (p.limCharacter));
        appliedCharacter = p.limCharacter;
    }
    double ceilDb = clampv (p.limCeilingDb, -24.0, 0.0);
    if (p.ditherBits != DitherBits::off)
    {
        // Reserve room for the dither + noise-shaped error so that the dithered output also
        // respects the ceiling (worst-case excursion in LSB of the chosen word length).
        static const double lsbs[] = { 2.0, 3.0, 8.0, 16.0 };
        const double lsb = p.ditherBits == DitherBits::bits16 ? 1.0 / 32768.0 : 1.0 / 8388608.0;
        ceilDb = gainToDb (dbToGain (ceilDb) - lsbs[(int) p.noiseShape] * lsb);
    }
    // Threshold semantics: a peak at the threshold is raised exactly to the ceiling.
    limDrive.setTarget (dbToGain (clampv (ceilDb - clampv (p.limThresholdDb, -40.0, 0.0), -24.0, 40.0)));
    ceilSmooth.setTarget (ceilDb);
    limiter.setTruePeak (p.truePeak);
    safety.setTruePeak (p.truePeak);

    clip.setParams (dbToGain (ceilDb), clampv (p.clipAmountPct, 0.0, 100.0) * 0.01,
                    clampv (p.clipShapePct, 0.0, 100.0) * 0.01, clampv (p.clipHarmonicsPct, 0.0, 100.0) * 0.01);

    inGain.setTarget (dbToGain (clampv (p.inputGainDb, -36.0, 36.0)));
    outGain.setTarget (dbToGain (clampv (p.outputGainDb, -48.0, 0.0)));
    dither.setMode (p.ditherBits, p.noiseShape);

    compFader.setEngaged (p.compEnabled);
    limFader.setEngaged (p.limEnabled);
    clipFader.setEngaged (p.clipEnabled && p.clipAmountPct > 0.0);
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

void MasteringEngine::process (double* L, double* R, int numSamples, const double* keyL, const double* keyR) noexcept
{
    ScopedNoDenormals noDenormals;
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (maxBlock, numSamples - done);
        processChunk (L + done, R + done, n, keyL ? keyL + done : nullptr, keyR ? keyR + done : nullptr);
        done += n;
    }
}

void MasteringEngine::processChunk (double* L, double* R, int n, const double* keyL, const double* keyR) noexcept
{
    std::copy (L, L + n, dryL.begin());
    std::copy (R, R + n, dryR.begin());
    inMeters.process (dryL.data(), dryR.data(), n);
    inLoud.process (dryL.data(), dryR.data(), n);

    // ---- input gain ----
    for (int i = 0; i < n; ++i) { const double g = inGain.next(); L[i] *= g; R[i] *= g; }

    // ---- bus compressor (zero latency, always running for seamless bypass) ----
    std::copy (L, L + n, tmpL.begin());
    std::copy (R, R + n, tmpR.begin());
    comp.process (tmpL.data(), tmpR.data(), n, keyL, keyR);
    for (int i = 0; i < n; ++i)
    {
        const double w = compFader.next();
        L[i] += w * (tmpL[(size_t) i] - L[i]);
        R[i] += w * (tmpR[(size_t) i] - R[i]);
    }

    // ---- maximizer: threshold drive + look-ahead limiter ----
    for (int i = 0; i < n; ++i)
    {
        const double g = limDrive.next();
        tmpL[(size_t) i] = L[i] * g;
        tmpR[(size_t) i] = R[i] * g;
        ceilBuf[(size_t) i] = ceilSmooth.next();
    }
    limiter.process (tmpL.data(), tmpR.data(), n, ceilBuf.data());
    for (int i = 0; i < n; ++i)
    {
        const double dl = limBypassDelay[0].process (L[i]), dr = limBypassDelay[1].process (R[i]);
        const double w = limFader.next();
        L[i] = dl + w * (tmpL[(size_t) i] - dl);
        R[i] = dr + w * (tmpR[(size_t) i] - dr);
    }

    // ---- soft clip (oversampled) ----
    {
        os.up (L, R, n);
        const double red = clip.process (os.osL(), os.osR(), n * osFactor);
        os.down (tmpL.data(), tmpR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const double dl = clipBypassDelay[0].process (L[i]), dr = clipBypassDelay[1].process (R[i]);
            const double w = clipFader.next();
            L[i] = dl + w * (tmpL[(size_t) i] - dl);
            R[i] = dr + w * (tmpR[(size_t) i] - dr);
        }
        if (! clipFader.isFullyBypassed()) atomicMax (clipMeter, (float) red);
    }

    // ---- true-peak output protection ----
    safety.process (L, R, n, ceilBuf.data());

    // ---- output gain (attenuation only, so the ceiling is never exceeded) ----
    for (int i = 0; i < n; ++i) { const double g = outGain.next(); L[i] *= g; R[i] *= g; }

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
        const double kdl = cgHp[0].process (cgShelf[0].process (dl)), kdr = cgHp[1].process (cgShelf[1].process (dr));
        const double kol = cgHp[2].process (cgShelf[2].process (L[i])), kor = cgHp[3].process (cgShelf[3].process (R[i]));
        const double ein = kdl * kdl + kdr * kdr, eout = kol * kol + kor * kor;
        cgInE = ein + cgCoef * (cgInE - ein);
        cgOutE = eout + cgCoef * (cgOutE - eout);
        if (cgInE > 1.0e-8 && cgOutE > 1.0e-10)
        {
            const double tgt = clampv (10.0 * std::log10 (cgInE / cgOutE), -40.0, 12.0);
            cgGainDb = tgt + cgSmooth * (cgGainDb - tgt);
        }
        const double g = dbToGain (cgGainDb * cgFader.next());
        double pl = L[i] * g, pr = R[i] * g;
        const double dw = diffFader.next();
        pl += dw * ((pl - dl) - pl);
        pr += dw * ((pr - dr) - pr);
        const double gw = globalFader.next();
        const double ol = dl + gw * (pl - dl), orr = dr + gw * (pr - dr);
        const double w0 = soloW[0].next(), w1 = soloW[1].next(), w2 = soloW[2].next(), w3 = soloW[3].next();
        L[i] = w0 * ol + w1 * orr;
        R[i] = w2 * ol + w3 * orr;
    }
    cgOut.store ((float) (P.constantGain ? cgGainDb : 0.0), std::memory_order_relaxed);
}

} // namespace mdsp
