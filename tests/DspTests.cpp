// AURUM Master — automated objective audio test-suite (no JUCE dependency)
//
// Every test measures the real engine/modules with synthetic reference signals and
// asserts objective criteria. Measured values are printed so the run doubles as a
// measurement report (see docs/MEASUREMENTS.md).
#include "TestUtils.h"
#include "../source/dsp/MasteringEngine.h"
#include "../source/dsp/LoudnessMeter.h"
#include "../source/dsp/Oversampler.h"
#include "../source/dsp/TruePeak.h"
#include "../source/dsp/Resampler.h"
#include "../source/dsp/Dither.h"
#include <chrono>
#include <map>

using namespace test;
using mdsp::EngineParams;
using mdsp::LimiterMode;

static const char* modeName (LimiterMode m)
{
    static const char* n[] = { "CLEAR", "TIGHT", "PUNCHY", "LOUD" };
    return n[(int) m];
}

/** Neutral parameters: every stage present but doing nothing. */
static EngineParams neutral()
{
    EngineParams p;
    p.compRatio = 1.0; p.compThresholdDb = 0.0; p.compAutoRelease = false;
    p.limCeilingDb = 0.0; p.limInputDb = 0.0; p.limMode = LimiterMode::clear;
    p.ditherBits = mdsp::DitherBits::off;
    return p;
}

/** Runs the engine, flushes the latency and returns the time-aligned output. */
static Stereo runEngine (const Stereo& in, const EngineParams& p, double fs, int block = 512, bool monitoring = false,
                         mdsp::MasteringEngine* external = nullptr)
{
    mdsp::MasteringEngine local;
    auto& eng = external ? *external : local;
    if (! external) { eng.prepare (fs, block); }
    eng.setParams (p);
    eng.setMonitoringEnabled (monitoring);
    if (! external) eng.reset();
    const int lat = eng.getLatencySamples();
    Stereo work = in;
    work.L.resize (in.size() + (size_t) lat, 0.0);
    work.R.resize (in.size() + (size_t) lat, 0.0);
    for (size_t pos = 0; pos < work.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, work.size() - pos);
        eng.process (work.L.data() + pos, work.R.data() + pos, n);
    }
    Stereo out;
    out.L.assign (work.L.begin() + lat, work.L.end());
    out.R.assign (work.R.begin() + lat, work.R.end());
    return out;
}

static double maxAbsDiff (const Buf& a, const Buf& b, size_t from = 0)
{
    double m = 0; for (size_t i = from; i < std::min (a.size(), b.size()); ++i) m = std::max (m, std::abs (a[i] - b[i]));
    return m;
}

// =====================================================================================
// 1. Loudness: EBU Tech 3341 / 3342 compliance signals
// =====================================================================================
static void testLoudness()
{
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto run = [fs] (const std::vector<std::pair<double, double>>& segs, mdsp::LoudnessMeter& m)
        {
            m.prepare (fs);
            for (auto& s : segs)
            {
                auto x = stereoSine (1000.0, s.first, fs, s.second);
                m.process (x.L.data(), x.R.data(), (int) x.size());
            }
        };
        const std::string sfx = " @" + fmt ("%.1f kHz", fs / 1000.0);
        mdsp::LoudnessMeter m;
        run ({ { -23.0, 20.0 } }, m);
        check ("EBU3341 #1 I/M/S -23 LUFS" + sfx,
               std::abs (m.getIntegrated() + 23.0) <= 0.1 && std::abs (m.getMomentary() + 23.0) <= 0.1 && std::abs (m.getShortTerm() + 23.0) <= 0.1,
               fmt ("I=%.3f", m.getIntegrated()) + fmt (" M=%.3f", m.getMomentary()) + fmt (" S=%.3f", m.getShortTerm()));
        run ({ { -33.0, 20.0 } }, m);
        check ("EBU3341 #2 I -33 LUFS" + sfx, std::abs (m.getIntegrated() + 33.0) <= 0.1, fmt ("I=%.3f", m.getIntegrated()));
        run ({ { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 } }, m);
        check ("EBU3341 #3 relative gate -> -23" + sfx, std::abs (m.getIntegrated() + 23.0) <= 0.1, fmt ("I=%.3f", m.getIntegrated()));
        run ({ { -72.0, 10.0 }, { -36.0, 10.0 }, { -23.0, 60.0 }, { -36.0, 10.0 }, { -72.0, 10.0 } }, m);
        check ("EBU3341 #4 abs+rel gate -> -23" + sfx, std::abs (m.getIntegrated() + 23.0) <= 0.1, fmt ("I=%.3f", m.getIntegrated()));
        run ({ { -26.0, 20.0 }, { -20.0, 20.1 }, { -26.0, 20.0 } }, m);
        check ("EBU3341 #5 -> -23" + sfx, std::abs (m.getIntegrated() + 23.0) <= 0.1, fmt ("I=%.3f", m.getIntegrated()));

        run ({ { -20.0, 20.0 }, { -30.0, 20.0 } }, m);
        check ("EBU3342 LRA #1 = 10 LU" + sfx, std::abs (m.getLoudnessRange() - 10.0) <= 1.0, fmt ("LRA=%.2f", m.getLoudnessRange()));
        run ({ { -20.0, 20.0 }, { -15.0, 20.0 } }, m);
        check ("EBU3342 LRA #2 = 5 LU" + sfx, std::abs (m.getLoudnessRange() - 5.0) <= 1.0, fmt ("LRA=%.2f", m.getLoudnessRange()));
        run ({ { -40.0, 20.0 }, { -20.0, 20.0 } }, m);
        check ("EBU3342 LRA #3 = 20 LU" + sfx, std::abs (m.getLoudnessRange() - 20.0) <= 1.0, fmt ("LRA=%.2f", m.getLoudnessRange()));
    }
}

// =====================================================================================
// 2. True peak detection
// =====================================================================================
static void testTruePeak()
{
    // EBU Tech 3341 #15-style: fs/4 sine with 45 deg phase -> samples at -3.01 dBFS, true peak 0 dBTP
    const double fs = 48000.0;
    struct Case { double f, phase, ampDb; };
    const Case cases[] = { { 12000.0, mdsp::kPi / 4, 0.0 }, { 12000.0, mdsp::kPi / 4, -6.0 }, { 8000.0, 0.3, -1.0 },
                           { 16000.0, 0.7, -2.0 }, { 19000.0, 0.11, -3.0 }, { 997.0, 0.0, -1.0 } };
    for (auto c : cases)
    {
        const auto x = sine (c.f, c.ampDb, fs, 1.0, c.phase);
        mdsp::TruePeakDetector d; d.prepare (fs);
        // skip the first 256 samples: the abrupt start of the test tone has genuine overshoot
        double tp = 0; for (size_t i = 0; i < x.size(); ++i) { const double v = d.process (x[i]); if (i > 256) tp = std::max (tp, v); }
        const double tpDb = mdsp::gainToDb (tp), spDb = peakDb (x);
        const double err = tpDb - c.ampDb;
        check ("TruePeak " + fmt ("%.0f Hz", c.f) + fmt (" @ %.0f dBFS", c.ampDb), err <= 0.2 && err >= -0.4,
               fmt ("sample=%.2f", spDb) + fmt (" TP=%.3f dBTP", tpDb) + fmt (" err=%+.3f dB", err));
    }
}

// =====================================================================================
// 3. Oversampler: integer latency, pass-band, null
// =====================================================================================
static void testOversampler()
{
    for (int factor : { 2, 4, 8 })
    {
        mdsp::Oversampler os; os.prepare (factor, 512);
        const int lat = os.getLatencyBaseSamples();
        const double fs = 44100.0;
        for (double f : { 1000.0, 10000.0, 18000.0, 20000.0 })
        {
            auto x = sine (f, -6.0, fs, 1.0);
            Buf yl (x.size()), yr (x.size());
            for (size_t p = 0; p < x.size(); p += 512)
            {
                const int n = (int) std::min<size_t> (512, x.size() - p);
                os.up (x.data() + p, x.data() + p, n);
                os.down (yl.data() + p, yr.data() + p, n);
            }
            // residual against delayed input
            double res = 0, sig = 0;
            for (size_t i = 4096; i < x.size(); ++i) { const double e = yl[i] - x[i - (size_t) lat]; res += e * e; sig += x[i] * x[i]; }
            const double nullDb = mdsp::powerToDb (res / sig);
            const double limit = f <= 18000.0 ? -100.0 : -40.0;
            check ("Oversampler x" + std::to_string (factor) + " null " + fmt ("%.0f Hz", f), nullDb < limit,
                   "latency=" + std::to_string (lat) + fmt (" residual=%.1f dB", nullDb));
        }
        os.reset();
    }
}

// =====================================================================================
// 4. Engine: null tests, bypass, latency
// =====================================================================================
static void testEngineNulls()
{
    const double fs = 48000.0;
    auto mix = syntheticMix (fs, 4.0, -12.0);
    {
        auto out = runEngine (mix, neutral(), fs);
        const double d = std::max (maxAbsDiff (out.L, mix.L), maxAbsDiff (out.R, mix.R));
        check ("Null: neutral settings == delayed input", d < 1.0e-12, fmt ("max |diff| = %.3g", d));
    }
    {
        auto p = neutral(); p.compEnabled = false; p.limEnabled = false;
        p.compRatio = 8; p.compThresholdDb = -40; p.limInputDb = 12; p.limMode = LimiterMode::loud; p.saturationPct = 80;
        auto out = runEngine (mix, p, fs);
        const double d = std::max (maxAbsDiff (out.L, mix.L), maxAbsDiff (out.R, mix.R));
        check ("Null: both modules bypassed (heavy settings) == input", d < 1.0e-12, fmt ("max |diff| = %.3g", d));
    }
    {
        auto p = neutral(); p.globalBypass = true; p.limInputDb = 12; p.limMode = LimiterMode::loud;
        auto out = runEngine (mix, p, fs, 512, true);
        const double d = std::max (maxAbsDiff (out.L, mix.L), maxAbsDiff (out.R, mix.R));
        check ("Null: global bypass (monitor path) == latency-compensated input", d < 1.0e-12, fmt ("max |diff| = %.3g", d));
    }
    {
        auto p = neutral(); p.difference = true;
        auto out = runEngine (mix, p, fs, 512, true);
        check ("Difference monitor at neutral settings is silent", peakDb (out.L) < -200 && peakDb (out.R) < -200,
               fmt ("peak = %.1f dBFS", std::max (peakDb (out.L), peakDb (out.R))));
    }
    // latency: impulse through the full heavy chain
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        mdsp::MasteringEngine e; e.prepare (sr, 256);
        EngineParams p; p.limMode = LimiterMode::punchy; p.limInputDb = 0; p.limCeilingDb = -0.1;
        p.compRatio = 2; p.compThresholdDb = -30;
        e.setParams (p); e.setMonitoringEnabled (false); e.reset();
        const int lat = e.getLatencySamples();
        Buf L ((size_t) lat + 2048, 0.0), R = L;
        L[100] = R[100] = 0.25;
        for (size_t pos = 0; pos < L.size(); pos += 256) e.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (256, L.size() - pos));
        size_t arg = 0; for (size_t i = 0; i < L.size(); ++i) if (std::abs (L[i]) > std::abs (L[arg])) arg = i;
        check ("Latency report matches measured impulse delay" + fmt (" @ %.1f kHz", sr / 1000.0), (int) arg - 100 == lat,
               "reported=" + std::to_string (lat) + " measured=" + std::to_string ((int) arg - 100) + fmt (" (%.2f ms)", 1000.0 * lat / sr));
    }
}

// =====================================================================================
// 5. Limiter: ceiling compliance in every mode, sample rates, signals
// =====================================================================================
static void lowpass20k (Buf& b, double fs)
{
    // 8th-order Butterworth at 20 kHz: typical of recorded programme material
    const double qs[4] = { 0.5098, 0.6013, 0.9000, 2.5629 };
    for (double q : qs) { mdsp::Biquad f; f.setCoefs (mdsp::BiquadCoefs::lowPass (fs, 20000.0, q)); for (auto& v : b) v = f.process (v); }
}

static void testLimiterCeiling()
{
    for (double fs : { 44100.0, 96000.0 })
    {
        auto mix = syntheticMix (fs, 8.0, -1.0);
        Stereo pink; pink.L = pinkNoise (fs, 8.0, -14.0, 1); pink.R = pinkNoise (fs, 8.0, -14.0, 2);
        for (int band = 0; band < 2; ++band)
        {
            // band 0: programme band-limited to 20 kHz; band 1: full-band synthetic worst case
            Stereo sigs[2] = { mix, pink };
            if (band == 0) for (auto& s : sigs) { lowpass20k (s.L, fs); lowpass20k (s.R, fs); }
            for (int m = 0; m < 4; ++m)
                for (double gain : { 6.0, 12.0, 18.0 })
                    for (int sig = 0; sig < 2; ++sig)
                    {
                        EngineParams p; p.compEnabled = false;
                        p.limMode = (LimiterMode) m; p.limInputDb = gain; p.limCeilingDb = -1.0; p.truePeak = true;
                        if (m == 3) { p.drivePct = 50; p.saturationPct = 40; }
                        auto out = runEngine (sigs[sig], p, fs);
                        const size_t from = (size_t) (0.05 * fs);
                        const double sp = std::max (peakDb (out.L, from), peakDb (out.R, from));
                        const double tp = std::max (referenceTruePeakDb (out.L, fs, from), referenceTruePeakDb (out.R, fs, from));
                        const double tol = band == 0 ? 0.05 : 0.35;
                        check (std::string ("Ceiling -1 dBTP ") + modeName ((LimiterMode) m) + (sig ? " pink" : " mix ") + (band ? " fullband" : " <20k") + fmt (" +%.0f dB", gain) + fmt (" @%.1fk", fs / 1000),
                               sp <= -1.0 + 1e-9 && tp <= -1.0 + tol,
                               fmt ("sample pk=%.3f", sp) + fmt (" TP(16x ref)=%.3f dBTP", tp));
                    }
        }
    }
}

// =====================================================================================
// 6. Modes are genuinely different
// =====================================================================================
static double integratedLufs (const Stereo& s, double fs)
{
    mdsp::LoudnessMeter m; m.prepare (fs); m.process (s.L.data(), s.R.data(), (int) s.size());
    return m.getIntegrated();
}

static void testModesDiffer()
{
    const double fs = 44100.0;
    auto mix = syntheticMix (fs, 8.0, -1.0);
    Stereo outs[4];
    double lufs[4];
    for (int m = 0; m < 4; ++m)
    {
        EngineParams p; p.compEnabled = false; p.limMode = (LimiterMode) m; p.limInputDb = 10.0; p.limCeilingDb = -1.0;
        outs[m] = runEngine (mix, p, fs);
        lufs[m] = integratedLufs (outs[m], fs);
    }
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b)
        {
            Buf d (outs[a].L.size());
            for (size_t i = 0; i < d.size(); ++i) d[i] = outs[a].L[i] - outs[b].L[i];
            const double rel = rmsDb (d) - rmsDb (outs[a].L);
            check (std::string ("Modes differ: ") + modeName ((LimiterMode) a) + " vs " + modeName ((LimiterMode) b), rel > -40.0,
                   fmt ("difference = %.1f dB rel.", rel));
        }
    check ("LOUD mode is louder than CLEAR at equal input gain", lufs[3] > lufs[0] + 0.3,
           fmt ("CLEAR %.2f LUFS", lufs[0]) + fmt (" TIGHT %.2f", lufs[1]) + fmt (" PUNCHY %.2f", lufs[2]) + fmt (" LOUD %.2f", lufs[3]));
}

// Ducking of a sustained 2 kHz tone by kick drums: PUNCHY should duck less than CLEAR
// Average level (dB) of a sustained 2 kHz tone, measured by synchronous demodulation
static double toneLevelDb (const Buf& y, double fs, double f, size_t from)
{
    double re = 0, im = 0;
    for (size_t i = from; i < y.size(); ++i)
    {
        const double ph = mdsp::kTwoPi * f * (double) i / fs;
        re += y[i] * std::cos (ph); im += y[i] * std::sin (ph);
    }
    const double n = (double) (y.size() - from);
    return mdsp::gainToDb (2.0 * std::sqrt (re * re + im * im) / n);
}

static void testPunchPreservation()
{
    // Kick drums over a sustained 2 kHz tone. A limiter that controls the kick peaks purely
    // with gain reduction pushes the sustained content down ("ducking"); PUNCHY hands the
    // short kick attacks to the oversampled clipper and should keep more of the tone.
    const double fs = 44100.0;
    const size_t N = (size_t) (6.0 * fs);
    Stereo s; s.L.assign (N, 0); s.R.assign (N, 0);
    for (size_t i = 0; i < N; ++i)
    {
        const double t = (double) i / fs, tb = std::fmod (t, 0.5);
        const double kick = 0.95 * std::sin (mdsp::kTwoPi * (50.0 * tb + 3.0 * (1 - std::exp (-tb * 40.0)))) * std::exp (-tb * 9.0);
        const double tone = 0.15 * std::sin (mdsp::kTwoPi * 2000.0 * t);
        s.L[i] = s.R[i] = kick + tone;
    }
    const double gainDb = 8.0, toneIn = mdsp::gainToDb (0.15) + gainDb;
    double duck[4];
    for (int m = 0; m < 4; ++m)
    {
        EngineParams p; p.compEnabled = false; p.limMode = (LimiterMode) m; p.limInputDb = gainDb; p.limCeilingDb = -1.0;
        auto out = runEngine (s, p, fs);
        duck[m] = toneLevelDb (out.L, fs, 2000.0, (size_t) fs) - toneIn;
    }
    check ("Attack preservation: PUNCHY ducks sustained content less than CLEAR", duck[2] > duck[0] + 0.5,
           fmt ("avg. tone level change: CLEAR %.2f dB", duck[0]) + fmt (" TIGHT %.2f", duck[1]) + fmt (" PUNCHY %.2f", duck[2]) + fmt (" LOUD %.2f", duck[3]));
}

// =====================================================================================
// 7. Distortion: LF modulation distortion and saturation aliasing
// =====================================================================================
static void testDistortion()
{
    const double fs = 48000.0;
    for (double f : { 40.0, 100.0, 1000.0 })
        for (int m = 0; m < 4; ++m)
        {
            auto x = stereoSine (f, -6.0, fs, 4.0);
            EngineParams p; p.compEnabled = false; p.limMode = (LimiterMode) m; p.limInputDb = 9.0; p.limCeilingDb = -1.0;
            auto out = runEngine (x, p, fs);
            const double t = thdnDb (out.L, fs, f, (size_t) (2.0 * fs));
            const double limit = m == 0 ? -45.0 : (m == 3 ? -18.0 : -25.0);
            check (std::string ("THD+N steady sine, 4 dB GR, ") + modeName ((LimiterMode) m) + fmt (" %.0f Hz", f), t < limit,
                   fmt ("THD+N = %.1f dB", t) + fmt (" (%.4f %%)", 100.0 * std::pow (10.0, t / 20.0)));
        }

    // aliasing of the oversampled saturation + clipper chain at 44.1 kHz
    const double fs2 = 44100.0;
    for (double f : { 1000.0, 5000.0, 9000.0 })
    {
        auto x = stereoSine (f, -3.0, fs2, 3.0);
        EngineParams p; p.compEnabled = false; p.limMode = LimiterMode::loud; p.limInputDb = 6.0; p.limCeilingDb = -1.0;
        p.drivePct = 100; p.saturationPct = 100; p.limiterAmountPct = 0;
        auto out = runEngine (x, p, fs2);
        const double nh = nonHarmonicDb (out.L, fs2, f, (size_t) fs2);
        check ("Aliasing (LOUD, drive 100 %, sat 100 %) " + fmt ("%.0f Hz", f), nh < -80.0, fmt ("non-harmonic energy = %.1f dB rel. fundamental", nh));
    }
}

// =====================================================================================
// 8. Compressor
// =====================================================================================
static void testCompressor()
{
    const double fs = 48000.0;
    for (double inDb : { -30.0, -20.0, -10.0, -4.0 })
    {
        auto x = stereoSine (1000.0, inDb, fs, 2.0);
        auto p = neutral(); p.compRatio = 4.0; p.compThresholdDb = -20.0; p.compKneeDb = 0.0; p.compAttackMs = 5; p.compReleaseMs = 100;
        auto out = runEngine (x, p, fs);
        const double outDb = peakDb (out.L, (size_t) fs);
        const double expect = inDb <= -20.0 ? inDb : -20.0 + (inDb + 20.0) / 4.0;
        check ("Compressor static curve 4:1 @ -20 dB, in " + fmt ("%.0f dB", inDb), std::abs (outDb - expect) < 0.25,
               fmt ("out=%.2f", outDb) + fmt (" expected=%.2f dB", expect));
    }
    // attack/release time constants (time to reach 63 % of final GR change)
    {
        const double fs2 = 48000.0;
        Stereo x = stereoSine (1000.0, -30.0, fs2, 1.0);
        append (x, stereoSine (1000.0, -6.0, fs2, 1.0));
        append (x, stereoSine (1000.0, -30.0, fs2, 1.0));
        mdsp::Compressor c; c.prepare (fs2);
        auto p = neutral(); p.compRatio = 10; p.compThresholdDb = -30; p.compKneeDb = 0; p.compAttackMs = 20; p.compReleaseMs = 200; p.compAutoRelease = false;
        c.setParams (p);
        std::vector<double> gr (x.size());
        for (size_t i = 0; i < x.size(); ++i) { double l = x.L[i], r = x.R[i]; c.process (&l, &r, 1); gr[i] = c.getCurrentGrDbA(); }
        const double grMax = gr[(size_t) (1.99 * fs2)];
        size_t ta = (size_t) fs2; while (gr[ta] < 0.632 * grMax) ++ta;
        size_t tr = (size_t) (2 * fs2); while (gr[tr] > 0.368 * grMax) ++tr;
        const double attMs = 1000.0 * (double) (ta - (size_t) fs2) / fs2, relMs = 1000.0 * (double) (tr - (size_t) (2 * fs2)) / fs2;
        check ("Compressor attack time ~20 ms", attMs > 12 && attMs < 30, fmt ("measured %.1f ms", attMs));
        check ("Compressor release time ~200 ms", relMs > 150 && relMs < 260, fmt ("measured %.1f ms", relMs));
    }
    // M/S independence
    {
        Stereo x; x.L = sine (1000.0, -6.0, fs, 2.0); x.R = x.L;
        auto side = sine (3000.0, -26.0, fs, 2.0);
        for (size_t i = 0; i < x.size(); ++i) { x.L[i] += side[i]; x.R[i] -= side[i]; }
        auto p = neutral(); p.compStereoMode = mdsp::CompStereoMode::midSide; p.compMsLinkPct = 0; p.compRatio = 4; p.compThresholdDb = -20; p.compKneeDb = 0;
        auto out = runEngine (x, p, fs);
        Buf sideOut (out.size()), sideIn (x.size());
        for (size_t i = 0; i < out.size(); ++i) { sideOut[i] = 0.5 * (out.L[i] - out.R[i]); sideIn[i] = 0.5 * (x.L[i] - x.R[i]); }
        const double dS = rmsDb (sideOut, (size_t) fs) - rmsDb (sideIn, (size_t) fs);
        check ("M/S unlinked: loud mid compressed, quiet side untouched", std::abs (dS) < 0.05, fmt ("side level change = %+.3f dB", dS));
        p.compMsLinkPct = 100;
        auto out2 = runEngine (x, p, fs);
        for (size_t i = 0; i < out.size(); ++i) sideOut[i] = 0.5 * (out2.L[i] - out2.R[i]);
        const double dS2 = rmsDb (sideOut, (size_t) fs) - rmsDb (sideIn, (size_t) fs);
        check ("M/S link 100 %: side follows mid gain reduction", dS2 < -3.0, fmt ("side level change = %+.2f dB", dS2));
        p.compStereoMode = mdsp::CompStereoMode::stereoLinked; p.compGrWidthPct = 0;
        auto out3 = runEngine (x, p, fs);
        for (size_t i = 0; i < out.size(); ++i) sideOut[i] = 0.5 * (out3.L[i] - out3.R[i]);
        const double dS3 = rmsDb (sideOut, (size_t) fs) - rmsDb (sideIn, (size_t) fs);
        check ("GR Width 0 %: side receives no gain reduction", std::abs (dS3) < 0.05, fmt ("side level change = %+.3f dB", dS3));
    }
    // sidechain HPF reduces GR from sub-bass
    {
        Stereo x = stereoSine (40.0, -6.0, fs, 2.0);
        auto p = neutral(); p.compRatio = 4; p.compThresholdDb = -20; p.compKneeDb = 0;
        const double a = peakDb (runEngine (x, p, fs).L, (size_t) fs);
        p.compScHpfHz = 200;
        const double b = peakDb (runEngine (x, p, fs).L, (size_t) fs);
        check ("Sidechain HPF 200 Hz reduces compression of 40 Hz", b > a + 6.0, fmt ("out without HPF %.2f dB", a) + fmt (", with HPF %.2f dB", b));
    }
}

// =====================================================================================
// 9. Stereo image
// =====================================================================================
static void testStereo()
{
    const double fs = 44100.0;
    auto mix = syntheticMix (fs, 4.0, -1.0);
    // hard-left content must never leak into the right channel
    Stereo left = mix; std::fill (left.R.begin(), left.R.end(), 0.0);
    for (int m = 0; m < 4; ++m)
    {
        EngineParams p; p.limMode = (LimiterMode) m; p.limInputDb = 10; p.compRatio = 3; p.compThresholdDb = -24;
        p.loPunchPct = 60; p.detailPct = 60; p.saturationPct = 50;
        auto out = runEngine (left, p, fs);
        check (std::string ("Stereo: no L->R leakage, ") + modeName ((LimiterMode) m), peakDb (out.R) < -280.0, fmt ("R peak = %.1f dBFS", peakDb (out.R)));
    }
    // panned source keeps its position under heavy limiting (linked detection)
    Stereo pan; pan.L = mix.L; pan.R = mix.L;
    for (auto& v : pan.R) v *= 0.5; // -6 dB right
    for (int m = 0; m < 4; ++m)
    {
        EngineParams p; p.compEnabled = false; p.limMode = (LimiterMode) m; p.limInputDb = 10;
        auto out = runEngine (pan, p, fs);
        const double bal = rmsDb (out.L, 4410) - rmsDb (out.R, 4410);
        check (std::string ("Stereo: pan position stable, ") + modeName ((LimiterMode) m), std::abs (bal - 6.0206) < 0.25, fmt ("L-R balance = %.3f dB (in 6.021)", bal));
    }
}

// =====================================================================================
// 10. Transient engine
// =====================================================================================
static void testTransients()
{
    const double fs = 48000.0;
    auto mix = syntheticMix (fs, 6.0, -12.0);
    auto measureCrest = [fs] (const Buf& b, bool low)
    {
        mdsp::Biquad f; f.setCoefs (low ? mdsp::BiquadCoefs::lowPass (fs, 120.0, 0.707) : mdsp::BiquadCoefs::highPass (fs, 5000.0, 0.707));
        Buf y (b.size()); for (size_t i = 0; i < b.size(); ++i) y[i] = f.process (b[i]);
        return peakDb (y, (size_t) fs) - rmsDb (y, (size_t) fs);
    };
    const double crestLo0 = measureCrest (mix.L, true);
    auto p = neutral(); p.loPunchPct = 100;
    auto out = runEngine (mix, p, fs);
    const double crestLo1 = measureCrest (out.L, true);
    check ("LoPunch 100 % raises low-band crest factor", crestLo1 > crestLo0 + 1.0, fmt ("crest %.2f -> ", crestLo0) + fmt ("%.2f dB", crestLo1));
    {
        // HF: steady noise bed (cymbal wash) + periodic short bursts (hats). Detail must lift the
        // bursts more than the steady bed.
        Stereo hf; hf.L = pinkNoise (fs, 6.0, -36.0, 11); hf.R = hf.L;
        std::mt19937 rng (5); std::uniform_real_distribution<double> ud (-1, 1);
        for (size_t i = 0; i < hf.size(); ++i)
        {
            const double t8 = std::fmod ((double) i / fs, 0.125);
            const double hat = 0.15 * std::exp (-t8 * 60.0) * ud (rng);
            hf.L[i] += hat; hf.R[i] += hat;
        }
        // attack-to-body ratio: HF energy in the first 3 ms after each onset vs. 5..40 ms after
        auto attackToBody = [fs] (const Buf& b)
        {
            mdsp::Biquad f; f.setCoefs (mdsp::BiquadCoefs::highPass (fs, 5000.0, 0.707));
            Buf y (b.size()); for (size_t i = 0; i < b.size(); ++i) y[i] = f.process (b[i]);
            double ea = 0, eb = 0;
            const size_t period = (size_t) (0.125 * fs);
            for (size_t on = period * 4; on + period < y.size(); on += period)
            {
                for (size_t i = 0; i < (size_t) (0.003 * fs); ++i) ea += y[on + i] * y[on + i];
                for (size_t i = (size_t) (0.005 * fs); i < (size_t) (0.040 * fs); ++i) eb += y[on + i] * y[on + i];
            }
            return 10.0 * std::log10 (ea / eb);
        };
        const double c0 = attackToBody (hf.L);
        p = neutral(); p.detailPct = 100;
        auto o = runEngine (hf, p, fs);
        const double c1 = attackToBody (o.L);
        check ("Detail 100 % raises HF attack-to-body ratio", c1 > c0 + 3.0, fmt ("attack/body %.2f -> ", c0) + fmt ("%.2f dB", c1));
    }
    {
        // kick-only programme: softening must lower the attack relative to the body
        Stereo k; k.L.assign ((size_t) (6 * fs), 0.0);
        for (size_t i = 0; i < k.L.size(); ++i)
        {
            const double tb = std::fmod ((double) i / fs, 0.5);
            k.L[i] = 0.25 * std::sin (mdsp::kTwoPi * (48.0 * tb + 3.0 * (1 - std::exp (-tb * 40.0)))) * std::exp (-tb * 7.0);
        }
        k.R = k.L;
        const double c0 = peakDb (k.L, (size_t) fs) - rmsDb (k.L, (size_t) fs);
        auto p2 = neutral(); p2.transientsPct = -100;
        auto o = runEngine (k, p2, fs);
        const double c1 = peakDb (o.L, (size_t) fs) - rmsDb (o.L, (size_t) fs);
        check ("Transients -100 % softens attacks (lower crest factor)", c1 < c0 - 1.0, fmt ("crest %.2f -> ", c0) + fmt ("%.2f dB", c1));
    }
}

// =====================================================================================
// 11. Dither
// =====================================================================================
static void testDither()
{
    const double fs = 44100.0;
    auto x = sine (997.0, -20.0, fs, 3.0);
    auto silence = Buf (x.size(), 0.0);
    for (int bits : { 16, 24 })
    {
        const double lsb = bits == 16 ? 1.0 / 32768.0 : 1.0 / 8388608.0;
        for (int sh = 0; sh < 4; ++sh)
        {
            mdsp::Dither d; d.prepare (fs);
            d.setMode (bits == 16 ? mdsp::DitherBits::bits16 : mdsp::DitherBits::bits24, (mdsp::NoiseShape) sh);
            Buf L = x, R = x;
            d.process (L.data(), R.data(), (int) L.size());
            bool onGrid = true;
            for (double v : L) { const double k = v / lsb; if (std::abs (k - std::round (k)) > 1e-6) { onGrid = false; break; } }
            Buf e (L.size()); for (size_t i = 0; i < e.size(); ++i) e[i] = L[i] - x[i];
            const double errDb = rmsDb (e);
            // silence: error statistics must not depend on the signal (no noise modulation)
            mdsp::Dither d2; d2.prepare (fs);
            d2.setMode (bits == 16 ? mdsp::DitherBits::bits16 : mdsp::DitherBits::bits24, (mdsp::NoiseShape) sh);
            Buf sL = silence, sR = silence; d2.process (sL.data(), sR.data(), (int) sL.size());
            const double silDb = rmsDb (sL);
            static const char* nm[] = { "none", "flat", "normal", "ultra" };
            std::string label = std::to_string (bits) + "-bit " + nm[sh];
            if (sh == 0)
            {
                const double expect = mdsp::gainToDb (lsb / 2.0);
                check ("Dither " + label + ": TPDF error power = LSB^2/4", std::abs (errDb - expect) < 0.3, fmt ("err %.2f dBFS", errDb) + fmt (" expected %.2f", expect));
            }
            check ("Dither " + label + ": output exactly on integer grid", onGrid, onGrid ? "ok" : "off-grid samples");
            check ("Dither " + label + ": no noise modulation (signal vs silence)", std::abs (errDb - silDb) < 0.3, fmt ("signal %.2f / ", errDb) + fmt ("silence %.2f dBFS", silDb));
            if (bits == 16 && sh >= 2)
            {
                // shaped noise must be lower than flat TPDF in the most sensitive region (1-5 kHz)
                auto band = [fs] (const Buf& b) {
                    auto p = powerSpectrum (b, 0, 65536); double s = 0; const double bin = fs / 65536.0;
                    for (size_t i = (size_t) (1000 / bin); i < (size_t) (5000 / bin); ++i) s += p[i];
                    return 10 * std::log10 (s);
                };
                mdsp::Dither dn; dn.prepare (fs); dn.setMode (mdsp::DitherBits::bits16, mdsp::NoiseShape::none);
                Buf nL = silence, nR = silence; dn.process (nL.data(), nR.data(), (int) nL.size());
                const double gain = band (nL) - band (sL);
                check ("Dither " + label + ": noise reduced in 1-5 kHz vs. unshaped", gain > 6.0, fmt ("improvement %.1f dB", gain));
            }
        }
    }
}

// =====================================================================================
// 12. Sample rates, robustness, automation smoothness, monitoring
// =====================================================================================
static void testRobustness()
{
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto mix = syntheticMix (fs, 3.0, -1.0);
        EngineParams p; p.limMode = LimiterMode::loud; p.limInputDb = 14; p.loPunchPct = 80; p.detailPct = 80; p.saturationPct = 60; p.drivePct = 60;
        p.compRatio = 3; p.compThresholdDb = -20; p.ditherBits = mdsp::DitherBits::bits24; p.limCeilingDb = -0.3;
        auto t0 = std::chrono::steady_clock::now();
        auto out = runEngine (mix, p, fs, 1024);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        bool finite = true; for (size_t i = 0; i < out.size(); ++i) if (! std::isfinite (out.L[i]) || ! std::isfinite (out.R[i])) finite = false;
        const double sp = std::max (peakDb (out.L), peakDb (out.R));
        check ("Sample rate " + fmt ("%.1f kHz", fs / 1000) + ": finite, ceiling held, real-time factor", finite && sp <= -0.3 + 1e-4, // +dither LSBs
               fmt ("peak %.3f dBFS, ", sp) + fmt ("%.1fx real time (all stages, 1 core)", 3.0 / secs));
    }
    // denormal / subnormal input must not slow down or produce NaN
    {
        const double fs = 48000;
        Stereo x; x.L.assign ((size_t) (2 * fs), 1.0e-310); x.R = x.L;
        auto loud = syntheticMix (fs, 1.0, -1.0);
        x.L.insert (x.L.begin(), loud.L.begin(), loud.L.end()); x.R.insert (x.R.begin(), loud.R.begin(), loud.R.end());
        EngineParams p; p.limInputDb = 10; p.limMode = LimiterMode::tight;
        auto t0 = std::chrono::steady_clock::now();
        auto out = runEngine (x, p, fs);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        bool finite = true; for (double v : out.L) if (! std::isfinite (v)) finite = false;
        check ("Denormal tail: finite output, no slowdown", finite && secs < 3.0, fmt ("%.2f s for 3 s of audio", secs));
    }
    // parameter automation: aggressive changes every 20 ms must not create clicks
    {
        const double fs = 48000;
        auto x = stereoSine (200.0, -8.0, fs, 4.0);
        // HF (> 12 kHz) peak of the output; filters run over the whole signal, onset excluded
        auto hfPeakDb = [fs] (const Buf& y)
        {
            mdsp::Biquad h1, h2; h1.setCoefs (mdsp::BiquadCoefs::highPass (fs, 12000, 0.54)); h2.setCoefs (mdsp::BiquadCoefs::highPass (fs, 12000, 1.31));
            double pk = 0;
            for (size_t i = 0; i < y.size(); ++i) { const double v = std::abs (h2.process (h1.process (y[i]))); if (i > (size_t) (0.25 * fs)) pk = std::max (pk, v); }
            return mdsp::gainToDb (pk);
        };
        auto runAutomated = [&] (bool switchModes, int fixedMode)
        {
            mdsp::MasteringEngine e; e.prepare (fs, 64); e.setMonitoringEnabled (false);
            EngineParams p; p.compRatio = 2; p.compThresholdDb = -20; p.limMode = (LimiterMode) fixedMode; p.limInputDb = 6;
            e.setParams (p); e.reset();
            Buf L = x.L, R = x.R;
            int k = 0;
            for (size_t pos = 0; pos < L.size(); pos += 64, ++k)
            {
                if (k % 15 == 0)
                {
                    const int st = k / 15;
                    if (switchModes) p.limMode = (LimiterMode) (st % 4);
                    else
                    {
                        p.limInputDb = st % 2 ? 12.0 : 2.0;
                        p.limCeilingDb = st % 3 == 0 ? -0.5 : -3.0;
                        p.compEnabled = st % 5 != 0;
                        p.limEnabled = st % 7 != 0;
                        p.loPunchPct = st % 2 ? 100 : 0;
                        p.compStereoMode = st % 2 ? mdsp::CompStereoMode::midSide : mdsp::CompStereoMode::stereoLinked;
                        p.compGrWidthPct = st % 3 ? 100 : 50;
                    }
                    e.setParams (p);
                }
                e.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (64, L.size() - pos));
            }
            return hfPeakDb (L);
        };
        const double a = runAutomated (false, 0);
        check ("Automation (gain/ceiling/bypass/M-S/width/LoPunch every 20 ms): no clicks", a < -80.0, fmt ("peak > 12 kHz = %.1f dBFS", a));
        double steady = -400;
        for (int m = 0; m < 4; ++m)
        {
            EngineParams p; p.compRatio = 2; p.compThresholdDb = -20; p.limInputDb = 6; p.limMode = (LimiterMode) m;
            steady = std::max (steady, hfPeakDb (runEngine (x, p, fs, 64).L));
        }
        const double sw = runAutomated (true, 0);
        check ("Mode switching every 20 ms: no clicks beyond the modes' own harmonics", sw < steady + 3.0,
               fmt ("switching %.1f dBFS", sw) + fmt (" vs. steady-state max %.1f dBFS (> 12 kHz)", steady));
    }
    // constant-gain monitoring
    {
        const double fs = 48000;
        auto mix = syntheticMix (fs, 12.0, -6.0);
        EngineParams p; p.limInputDb = 12; p.constantGain = true; p.compEnabled = false;
        auto out = runEngine (mix, p, fs, 512, true);
        Stereo tailIn, tailOut;
        const size_t from = (size_t) (6 * fs);
        tailIn.L.assign (mix.L.begin() + (long) from, mix.L.end()); tailIn.R.assign (mix.R.begin() + (long) from, mix.R.end());
        tailOut.L.assign (out.L.begin() + (long) from, out.L.end()); tailOut.R.assign (out.R.begin() + (long) from, out.R.end());
        const double li = integratedLufs (tailIn, fs), lo = integratedLufs (tailOut, fs);
        p.constantGain = false;
        auto raw = runEngine (mix, p, fs, 512, true);
        Stereo tailRaw; tailRaw.L.assign (raw.L.begin() + (long) from, raw.L.end()); tailRaw.R.assign (raw.R.begin() + (long) from, raw.R.end());
        const double lr = integratedLufs (tailRaw, fs);
        check ("Constant gain monitoring matches input loudness", std::abs (lo - li) < 1.0,
               fmt ("input %.2f LUFS, ", li) + fmt ("processed %.2f, ", lr) + fmt ("monitored %.2f", lo));
    }
    // solos
    {
        const double fs = 48000;
        Stereo x; x.L = sine (500, -10, fs, 1); x.R = sine (700, -10, fs, 1);
        auto p = neutral(); p.solo = mdsp::MonitorSolo::left;
        auto out = runEngine (x, p, fs, 512, true);
        check ("Solo Left routes L to both outputs", maxAbsDiff (out.L, x.L, 4800) < 1e-12 && maxAbsDiff (out.R, x.L, 4800) < 1e-12, "ok");
        p.solo = mdsp::MonitorSolo::side;
        out = runEngine (x, p, fs, 512, true);
        double e = 0; for (size_t i = 4800; i < x.size(); ++i) e = std::max (e, std::abs (out.L[i] - 0.5 * (x.L[i] - x.R[i])));
        check ("Solo Side outputs (L-R)/2", e < 1e-12, fmt ("max err %.2g", e));
    }
}

// =====================================================================================
// 13. Resampler (used for import/export)
// =====================================================================================
static void testResampler()
{
    struct C { double in, out; };
    for (auto c : { C { 48000, 44100 }, C { 44100, 48000 }, C { 44100, 96000 }, C { 192000, 44100 } })
    {
        auto x = sine (1000.0, -3.0, c.in, 3.0);
        mdsp::SincResampler r (c.in, c.out);
        auto y = r.process (x.data(), x.size());
        const double t = thdnDb (y, c.out, 1000.0, (size_t) c.out, 65536, std::min (c.in, c.out) * 0.45);
        auto x2 = sine (18000.0, -3.0, c.in, 1.0);
        auto y2 = r.process (x2.data(), x2.size());
        const double g = rmsDb (y2, (size_t) (0.2 * c.out), (size_t) (0.8 * c.out)) - rmsDb (x2, (size_t) (0.2 * c.in), (size_t) (0.8 * c.in));
        check ("Resampler " + fmt ("%.1fk", c.in / 1000) + fmt (" -> %.1fk", c.out / 1000), t < -110.0 && std::abs (g) < 0.01,
               fmt ("THD+N(1 kHz) %.1f dB, ", t) + fmt ("18 kHz gain %+.4f dB", g));
    }
}

int main (int argc, char** argv)
{
    std::map<std::string, void (*)()> suites = {
        { "loudness", testLoudness }, { "truepeak", testTruePeak }, { "oversampler", testOversampler },
        { "nulls", testEngineNulls }, { "ceiling", testLimiterCeiling }, { "modes", testModesDiffer },
        { "punch", testPunchPreservation }, { "distortion", testDistortion }, { "compressor", testCompressor },
        { "stereo", testStereo }, { "transients", testTransients }, { "dither", testDither },
        { "robustness", testRobustness }, { "resampler", testResampler },
    };
    std::vector<std::string> run;
    for (int i = 1; i < argc; ++i) run.push_back (argv[i]);
    if (run.empty()) for (auto& s : suites) run.push_back (s.first);
    for (auto& s : run)
    {
        auto it = suites.find (s);
        if (it == suites.end()) { std::printf ("unknown suite %s\n", s.c_str()); return 2; }
        std::printf ("\n== %s ==\n", s.c_str());
        it->second();
    }
    int fails = 0; for (auto& r : results()) if (! r.pass) ++fails;
    std::printf ("\n%zu checks, %d failed\n", results().size(), fails);
    return fails == 0 ? 0 : 1;
}
