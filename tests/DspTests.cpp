// AURUM Master — automated objective audio test-suite (no JUCE dependency)
//
// Every test measures the real engine/modules with synthetic reference signals and asserts
// objective criteria. Measured values are printed so the run doubles as a measurement report
// (see docs/MEASUREMENTS.md).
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

/** Neutral parameters: every stage present but doing nothing (for signals peaking at -12 dBFS). */
static EngineParams neutral()
{
    EngineParams p;
    p.compThresholdDb = 0.0;           // 2:1 knee starts at -5 dBFS
    p.limThresholdDb = 0.0; p.limCeilingDb = 0.0;
    p.clipAmountPct = 0.0;
    p.ditherBits = mdsp::DitherBits::off;
    return p;
}

/** Maximizer-only parameters (compressor bypassed). */
static EngineParams maxOnly (double character, double thresholdDb, double ceilingDb = -1.0, double clipPct = 0.0)
{
    EngineParams p;
    p.compEnabled = false;
    p.limCharacter = character; p.limThresholdDb = thresholdDb; p.limCeilingDb = ceilingDb;
    p.clipAmountPct = clipPct;
    return p;
}

/** Runs the engine, flushes the latency and returns the time-aligned output. */
static Stereo runEngine (const Stereo& in, const EngineParams& p, double fs, int block = 512, bool monitoring = false,
                         const Stereo* key = nullptr)
{
    mdsp::MasteringEngine eng;
    eng.setParams (p);
    eng.prepare (fs, block);
    eng.setMonitoringEnabled (monitoring);
    eng.reset();
    const int lat = eng.getLatencySamples();
    Stereo work = in;
    work.L.resize (in.size() + (size_t) lat, 0.0);
    work.R.resize (in.size() + (size_t) lat, 0.0);
    Stereo k;
    if (key) { k = *key; k.L.resize (work.size(), 0.0); k.R.resize (work.size(), 0.0); }
    for (size_t pos = 0; pos < work.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, work.size() - pos);
        eng.process (work.L.data() + pos, work.R.data() + pos, n, key ? k.L.data() + pos : nullptr, key ? k.R.data() + pos : nullptr);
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

static double integratedLufs (const Stereo& s, double fs)
{
    mdsp::LoudnessMeter m; m.prepare (fs); m.process (s.L.data(), s.R.data(), (int) s.size());
    return m.getIntegrated();
}

static void lowpass20k (Buf& b, double fs)
{
    const double qs[4] = { 0.5098, 0.6013, 0.9000, 2.5629 }; // 8th-order Butterworth at 20 kHz
    for (double q : qs) { mdsp::Biquad f; f.setCoefs (mdsp::BiquadCoefs::lowPass (fs, 20000.0, q)); for (auto& v : b) v = f.process (v); }
}

static double rel (const Buf& a, const Buf& b)
{
    Buf d (a.size()); for (size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i];
    return rmsDb (d) - rmsDb (a);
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
// 4. Engine: null tests, bypasses, latency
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
        auto p = neutral(); p.compEnabled = false; p.limEnabled = false; p.clipEnabled = false;
        p.compThresholdDb = -40; p.compRatioIndex = 2; p.compMakeupDb = 10; p.limThresholdDb = -20; p.limCharacter = 0; p.clipAmountPct = 80;
        auto out = runEngine (mix, p, fs);
        const double d = std::max (maxAbsDiff (out.L, mix.L), maxAbsDiff (out.R, mix.R));
        check ("Null: compressor, maximizer and soft clip bypassed (heavy settings) == input", d < 1.0e-12, fmt ("max |diff| = %.3g", d));
    }
    {
        auto p = neutral(); p.clipEnabled = true; p.clipAmountPct = 0.0;
        auto out = runEngine (mix, p, fs);
        const double d = std::max (maxAbsDiff (out.L, mix.L), maxAbsDiff (out.R, mix.R));
        check ("Null: soft clip enabled at 0 % amount is bit-transparent", d < 1.0e-12, fmt ("max |diff| = %.3g", d));
    }
    {
        auto p = neutral(); p.globalBypass = true; p.limThresholdDb = -20; p.compThresholdDb = -30;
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
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        mdsp::MasteringEngine e;
        EngineParams p; p.compThresholdDb = -30; p.limThresholdDb = -6; p.clipAmountPct = 50;
        e.setParams (p); e.prepare (sr, 256); e.setMonitoringEnabled (false); e.reset();
        const int lat = e.getLatencySamples();
        Buf L ((size_t) lat + 4096, 0.0), R = L;
        L[100] = R[100] = 0.25;
        for (size_t pos = 0; pos < L.size(); pos += 256) e.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (256, L.size() - pos));
        size_t arg = 0; for (size_t i = 0; i < L.size(); ++i) if (std::abs (L[i]) > std::abs (L[arg])) arg = i;
        check ("Latency report matches measured impulse delay" + fmt (" @ %.1f kHz", sr / 1000.0), (int) arg - 100 == lat,
               "reported=" + std::to_string (lat) + " measured=" + std::to_string ((int) arg - 100) + fmt (" (%.2f ms)", 1000.0 * lat / sr));
    }
}

// =====================================================================================
// 5. Maximizer: ceiling compliance (every character, soft clip on/off, sample rates)
// =====================================================================================
static void testLimiterCeiling()
{
    for (double fs : { 44100.0, 96000.0 })
    {
        auto mix = syntheticMix (fs, 8.0, -1.0);
        Stereo pink; pink.L = pinkNoise (fs, 8.0, -14.0, 1); pink.R = pinkNoise (fs, 8.0, -14.0, 2);
        for (int band = 0; band < 2; ++band)
        {
            Stereo sigs[2] = { mix, pink };
            if (band == 0) for (auto& s : sigs) { lowpass20k (s.L, fs); lowpass20k (s.R, fs); }
            for (double ch : { 0.0, 5.0, 10.0 })
            {
                if (band == 1 && ch != 5.0) continue;
                for (double clipPct : { 0.0, 60.0 })
                    for (double thr : { -7.0, -19.0 })
                        for (int sig = 0; sig < 2; ++sig)
                        {
                            auto p = maxOnly (ch, thr, -1.0, clipPct);
                            p.clipShapePct = 50; p.clipHarmonicsPct = clipPct > 0 ? 30 : 0;
                            auto out = runEngine (sigs[sig], p, fs);
                            const size_t from = (size_t) (0.05 * fs);
                            const double sp = std::max (peakDb (out.L, from), peakDb (out.R, from));
                            const double tp = std::max (referenceTruePeakDb (out.L, fs, from), referenceTruePeakDb (out.R, fs, from));
                            const double tol = band == 0 ? 0.05 : 0.35;
                            check ("Ceiling -1 dBTP char " + fmt ("%.0f", ch) + (clipPct > 0 ? " +clip" : "      ") + (sig ? " pink" : " mix ")
                                       + (band ? " fullband" : " <20k") + fmt (" thr %.0f", thr) + fmt (" @%.1fk", fs / 1000),
                                   sp <= -1.0 + 1e-9 && tp <= -1.0 + tol, fmt ("sample pk=%.3f", sp) + fmt (" TP(16x ref)=%.3f dBTP", tp));
                        }
            }
        }
    }
    // -0.3 dBTP target
    {
        const double fs = 48000;
        auto mix = syntheticMix (fs, 6.0, -1.0); lowpass20k (mix.L, fs); lowpass20k (mix.R, fs);
        auto out = runEngine (mix, maxOnly (5, -12, -0.3, 40), fs);
        const double tp = std::max (referenceTruePeakDb (out.L, fs, 2400), referenceTruePeakDb (out.R, fs, 2400));
        check ("Ceiling -0.3 dBTP (char 5, clip 40 %)", tp <= -0.3 + 0.05, fmt ("TP(16x ref)=%.3f dBTP", tp));
    }
    // output gain lowers the level after protection
    {
        const double fs = 48000;
        auto mix = syntheticMix (fs, 4.0, -1.0);
        auto p = maxOnly (5, -10, -1.0); p.outputGainDb = -3.0;
        auto out = runEngine (mix, p, fs);
        const double sp = std::max (peakDb (out.L, 2400), peakDb (out.R, 2400));
        check ("Output gain -3 dB after true-peak protection", sp <= -4.0 + 1e-9 && sp > -4.2, fmt ("sample peak %.3f dBFS", sp));
    }
}

// =====================================================================================
// 6. Character control changes the limiter's behaviour continuously
// =====================================================================================
static double toneLevelDb (const Buf& y, double fs, double f, size_t from)
{
    double re = 0, im = 0;
    for (size_t i = from; i < y.size(); ++i)
    {
        const double ph = mdsp::kTwoPi * f * (double) i / fs;
        re += y[i] * std::cos (ph); im += y[i] * std::sin (ph);
    }
    return mdsp::gainToDb (2.0 * std::sqrt (re * re + im * im) / (double) (y.size() - from));
}

static void testCharacter()
{
    const double fs = 44100.0;
    auto mix = syntheticMix (fs, 8.0, -1.0);
    const double chars[] = { 0.0, 2.5, 5.0, 7.5, 10.0 };
    Stereo outs[5]; double lufs[5];
    for (int k = 0; k < 5; ++k) { outs[k] = runEngine (mix, maxOnly (chars[k], -11.0), fs); lufs[k] = integratedLufs (outs[k], fs); }
    for (int a = 0; a < 5; a += 2)
        for (int b = a + 2; b < 5; b += 2)
        {
            const double r = rel (outs[a].L, outs[b].L);
            check ("Character " + fmt ("%.0f", chars[a]) + " vs " + fmt ("%.0f", chars[b]) + " changes the output", r > -45.0, fmt ("difference %.1f dB rel.", r));
        }
    bool mono = true; for (int k = 1; k < 5; ++k) if (lufs[k] > lufs[k - 1] + 0.02) mono = false;
    check ("Character: loudness decreases monotonically from fast (0) to smooth (10)", mono && lufs[0] > lufs[4] + 0.2,
           fmt ("LUFS 0:%.2f", lufs[0]) + fmt (" 2.5:%.2f", lufs[1]) + fmt (" 5:%.2f", lufs[2]) + fmt (" 7.5:%.2f", lufs[3]) + fmt (" 10:%.2f", lufs[4]));

    // distortion on a steady 40 Hz sine at ~4 dB GR must fall as Character rises
    // (above ~100 Hz a steady tone is held by the look-ahead window and is distortion-free at any setting)
    double thd[5];
    for (int k = 0; k < 5; ++k)
    {
        auto x = stereoSine (40.0, -6.0, 48000.0, 4.0);
        auto out = runEngine (x, maxOnly (chars[k], -10.0), 48000.0);
        thd[k] = thdnDb (out.L, 48000.0, 40.0, 96000);
    }
    bool dec = true; for (int k = 1; k < 5; ++k) if (thd[k] > thd[k - 1] + 0.5) dec = false;
    check ("Character: limiter distortion falls from aggressive (0) to transparent (10)", dec && thd[4] < -55.0 && thd[0] > thd[4] + 10.0,
           fmt ("THD+N 40 Hz: 0:%.1f", thd[0]) + fmt (" 2.5:%.1f", thd[1]) + fmt (" 5:%.1f", thd[2]) + fmt (" 7.5:%.1f", thd[3]) + fmt (" 10:%.1f dB", thd[4]));

    // ducking of a sustained tone by kick drums: fast recovery at low Character
    {
        const size_t N = (size_t) (6.0 * fs);
        Stereo s; s.L.assign (N, 0); s.R.assign (N, 0);
        for (size_t i = 0; i < N; ++i)
        {
            const double t = (double) i / fs, tb = std::fmod (t, 0.5);
            const double kick = 0.95 * std::sin (mdsp::kTwoPi * (50.0 * tb + 3.0 * (1 - std::exp (-tb * 40.0)))) * std::exp (-tb * 9.0);
            s.L[i] = s.R[i] = kick + 0.15 * std::sin (mdsp::kTwoPi * 2000.0 * t);
        }
        const double toneIn = mdsp::gainToDb (0.15) + 7.0;
        double duck[3]; const double cs[3] = { 0, 5, 10 };
        for (int k = 0; k < 3; ++k) duck[k] = toneLevelDb (runEngine (s, maxOnly (cs[k], -8.0), fs).L, fs, 2000.0, (size_t) fs) - toneIn;
        check ("Character: transient handling (avg. ducking of sustained content by kicks)", duck[0] > duck[2],
               fmt ("char 0: %.2f dB", duck[0]) + fmt (", 5: %.2f dB", duck[1]) + fmt (", 10: %.2f dB", duck[2]));
    }
    // sweeping Character while limiting must not click
    {
        const double fs2 = 48000;
        auto x = stereoSine (200.0, -8.0, fs2, 4.0);
        mdsp::MasteringEngine e; auto p = maxOnly (0, -12); e.setParams (p); e.prepare (fs2, 64); e.setMonitoringEnabled (false); e.reset();
        Buf L = x.L, R = x.R;
        int k = 0;
        for (size_t pos = 0; pos < L.size(); pos += 64, ++k)
        {
            p.limCharacter = 5.0 + 5.0 * std::sin (k * 0.02); e.setParams (p);
            e.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (64, L.size() - pos));
        }
        mdsp::Biquad h1, h2; h1.setCoefs (mdsp::BiquadCoefs::highPass (fs2, 12000, 0.54)); h2.setCoefs (mdsp::BiquadCoefs::highPass (fs2, 12000, 1.31));
        double pk = 0; for (size_t i = 0; i < L.size(); ++i) { const double v = std::abs (h2.process (h1.process (L[i]))); if (i > 12000) pk = std::max (pk, v); }
        double steady = -400;
        for (double c : { 0.0, 10.0 })
        {
            auto o = runEngine (x, maxOnly (c, -12), fs2, 64);
            mdsp::Biquad a1, a2; a1.setCoefs (mdsp::BiquadCoefs::highPass (fs2, 12000, 0.54)); a2.setCoefs (mdsp::BiquadCoefs::highPass (fs2, 12000, 1.31));
            double s = 0; for (size_t i = 0; i < o.L.size(); ++i) { const double v = std::abs (a2.process (a1.process (o.L[i]))); if (i > 12000) s = std::max (s, v); }
            steady = std::max (steady, mdsp::gainToDb (s));
        }
        check ("Character automation sweep: no clicks", mdsp::gainToDb (pk) < steady + 3.0,
               fmt ("> 12 kHz: sweep %.1f dBFS", mdsp::gainToDb (pk)) + fmt (" vs steady max %.1f", steady));
    }
}

// =====================================================================================
// 7. Soft clip stage
// =====================================================================================
static double harmonicDb (const Buf& y, double fs, double f0, int h, size_t from)
{
    const double f = f0 * h;
    double re = 0, im = 0, r1 = 0, i1 = 0;
    for (size_t i = from; i < y.size(); ++i)
    {
        const double ph = mdsp::kTwoPi * (double) i / fs;
        re += y[i] * std::cos (ph * f); im += y[i] * std::sin (ph * f);
        r1 += y[i] * std::cos (ph * f0); i1 += y[i] * std::sin (ph * f0);
    }
    return 10.0 * std::log10 ((re * re + im * im + 1e-300) / (r1 * r1 + i1 * i1));
}

static void testSoftClip()
{
    const double fs = 44100.0;
    auto mix = syntheticMix (fs, 8.0, -1.0); lowpass20k (mix.L, fs); lowpass20k (mix.R, fs);
    const auto base = runEngine (mix, maxOnly (5, -9), fs);
    const double l0 = integratedLufs (base, fs);
    for (double amt : { 25.0, 50.0, 100.0 })
    {
        auto out = runEngine (mix, maxOnly (5, -9, -1.0, amt), fs);
        const double l1 = integratedLufs (out, fs);
        const double tp = std::max (referenceTruePeakDb (out.L, fs, 4410), referenceTruePeakDb (out.R, fs, 4410));
        check ("Soft clip " + fmt ("%.0f %%", amt) + ": denser/louder at the same ceiling", l1 > l0 + 0.5 * amt / 100.0 && tp <= -1.0 + 0.05,
               fmt ("LUFS %.2f -> ", l0) + fmt ("%.2f", l1) + fmt (", TP %.3f dBTP", tp));
    }
    // clip bypass: amount set but stage bypassed == no clip
    {
        auto p = maxOnly (5, -9, -1.0, 80); p.clipEnabled = false;
        const double d = maxAbsDiff (runEngine (mix, p, fs).L, base.L);
        check ("Soft clip bypass removes the stage exactly", d < 1e-12, fmt ("max |diff| = %.3g", d));
    }
    // shape: hard knee produces more high-order harmonics than a smooth knee
    {
        auto x = stereoSine (500.0, -1.0, 48000.0, 2.0);
        auto ps = maxOnly (10, -1.0, -1.0, 100); ps.clipShapePct = 0;
        auto ph = ps; ph.clipShapePct = 100;
        const auto ys = runEngine (x, ps, 48000.0).L, yh = runEngine (x, ph, 48000.0).L;
        const double s9 = harmonicDb (ys, 48000, 500, 9, 9600), h9 = harmonicDb (yh, 48000, 500, 9, 9600);
        check ("Soft clip Shape: hard knee has more high-order (9th) harmonics than smooth", h9 > s9 + 6.0, fmt ("9th: smooth %.1f dB", s9) + fmt (", hard %.1f dB", h9));
    }
    // harmonics: 0 % -> odd only, 100 % -> strong 2nd harmonic
    {
        auto x = stereoSine (500.0, -1.0, 48000.0, 2.0);
        auto p0 = maxOnly (10, -1.0, -1.0, 100); p0.clipHarmonicsPct = 0;
        auto p1 = p0; p1.clipHarmonicsPct = 100;
        const double h0 = harmonicDb (runEngine (x, p0, 48000.0).L, 48000, 500, 2, 9600);
        const double h1 = harmonicDb (runEngine (x, p1, 48000.0).L, 48000, 500, 2, 9600);
        check ("Soft clip Harmonics: 0 % symmetric (no 2nd), 100 % adds even order", h0 < -100.0 && h1 > -50.0, fmt ("2nd harmonic %.1f dB", h0) + fmt (" -> %.1f dB", h1));
    }
    // aliasing of the oversampled clipper at full settings
    for (double f : { 1000.0, 5000.0, 9000.0 })
    {
        auto x = stereoSine (f, -1.0, fs, 3.0);
        auto p = maxOnly (10, -1.0, -1.0, 100); p.clipShapePct = 100; p.clipHarmonicsPct = 100;
        const double nh = nonHarmonicDb (runEngine (x, p, fs).L, fs, f, (size_t) fs);
        check ("Soft clip aliasing (amount/shape/harmonics 100 %) " + fmt ("%.0f Hz", f), nh < -80.0, fmt ("non-harmonic energy %.1f dB rel. fundamental", nh));
    }
}

// =====================================================================================
// 8. Distortion of compressor and limiter on steady tones
// =====================================================================================
static void testDistortion()
{
    const double fs = 48000.0;
    for (double f : { 40.0, 100.0, 1000.0 })
    {
        auto x = stereoSine (f, -6.0, fs, 4.0);
        auto out = runEngine (x, maxOnly (10, -10.0), fs);
        const double t = thdnDb (out.L, fs, f, (size_t) (2.0 * fs));
        check ("Limiter THD+N, character 10, ~4 dB GR " + fmt ("%.0f Hz", f), t < (f < 50 ? -45.0 : -60.0), fmt ("THD+N = %.1f dB", t));
    }
    // compressor: gentle glue settings are clean; aggressive settings add character
    for (double f : { 100.0, 1000.0 })
    {
        auto x = stereoSine (f, -6.0, fs, 5.0);
        auto g = neutral(); g.compThresholdDb = -16; g.compRatioIndex = 0; g.compAttackIndex = 5; g.compReleaseIndex = 3;
        auto a = neutral(); a.compThresholdDb = -24; a.compRatioIndex = 2; a.compAttackIndex = 0; a.compReleaseIndex = 0;
        const double tg = thdnDb (runEngine (x, g, fs).L, fs, f, (size_t) (3.0 * fs));
        const double ta = thdnDb (runEngine (x, a, fs).L, fs, f, (size_t) (3.0 * fs));
        check ("Bus comp " + fmt ("%.0f Hz", f) + ": glue (2:1, 30 ms, 1.2 s) clean, aggressive (10:1, 0.1 ms, 0.1 s) characterful",
               tg < (f < 500 ? -45.0 : -65.0) && ta > tg + 6.0, fmt ("THD+N glue %.1f dB", tg) + fmt (", aggressive %.1f dB", ta));
    }
}

// =====================================================================================
// 9. Bus compressor
// =====================================================================================
static void testCompressor()
{
    const double fs = 48000.0;
    // static curve, well above the knee, all ratios
    for (int ri = 0; ri < 3; ++ri)
    {
        const double ratio = mdsp::BusCompSteps::ratios[ri];
        for (double over : { 10.0, 18.0 })
        {
            const double thr = -24.0, inDb = thr + over;
            auto x = stereoSine (1000.0, inDb, fs, 3.0);
            auto p = neutral(); p.compThresholdDb = thr; p.compRatioIndex = ri; p.compAttackIndex = 4; p.compReleaseIndex = 3;
            const double outDb = peakDb (runEngine (x, p, fs).L, (size_t) (2 * fs));
            const double expect = inDb - mdsp::BusCompressor::staticGr (inDb, thr, ratio);
            // the RC peak detector settles slightly below the waveform peak (like the analog circuit)
            check ("Bus comp static curve " + fmt ("%.0f:1", ratio) + fmt (", %.0f dB over threshold", over), std::abs (outDb - expect) < 0.5,
                   fmt ("out %.2f", outDb) + fmt (" expected %.2f dBFS", expect));
        }
    }
    // below the knee: exact unity
    {
        auto x = stereoSine (1000.0, -30.0, fs, 1.0);
        auto p = neutral(); p.compThresholdDb = -20; p.compRatioIndex = 2;
        const double d = maxAbsDiff (runEngine (x, p, fs).L, x.L);
        check ("Bus comp below the knee is exactly unity gain", d < 1e-15, fmt ("max |diff| = %.3g", d));
    }
    // attack ordering and range, measured on the gain reduction of a +20 dB step
    {
        double t63[6];
        for (int ai = 0; ai < 6; ++ai)
        {
            Stereo x = stereoSine (1000.0, -40.0, fs, 0.5);
            append (x, stereoSine (1000.0, -6.0, fs, 0.5));
            mdsp::BusCompressor c; c.prepare (fs);
            auto p = neutral(); p.compThresholdDb = -30; p.compRatioIndex = 2; p.compAttackIndex = ai; p.compReleaseIndex = 3;
            c.setParams (p); c.reset();
            std::vector<double> gr (x.size());
            for (size_t i = 0; i < x.size(); ++i) { double l = x.L[i], r = x.R[i]; c.process (&l, &r, 1); gr[i] = c.getCurrentGrDb (0); }
            const double grMax = gr[x.size() - 1];
            size_t t = (size_t) (0.5 * fs); while (t < gr.size() && gr[t] < 0.632 * grMax) ++t;
            t63[ai] = 1000.0 * (double) (t - (size_t) (0.5 * fs)) / fs;
        }
        bool ordered = true; for (int ai = 1; ai < 6; ++ai) if (t63[ai] <= t63[ai - 1]) ordered = false;
        check ("Bus comp attack steps are ordered (time to 63 % GR)", ordered && t63[5] > 3.0 && t63[5] < 60.0 && t63[0] < 1.0,
               fmt ("0.1:%.2f", t63[0]) + fmt (" 0.3:%.2f", t63[1]) + fmt (" 1:%.2f", t63[2]) + fmt (" 3:%.2f", t63[3]) + fmt (" 10:%.2f", t63[4]) + fmt (" 30:%.2f ms", t63[5]));
    }
    // release: dB-linear recovery, ordered steps
    {
        double rate[4];
        for (int ri = 0; ri < 4; ++ri)
        {
            Stereo x = stereoSine (1000.0, -6.0, fs, 1.0);
            append (x, stereoSine (1000.0, -60.0, fs, 3.0));
            mdsp::BusCompressor c; c.prepare (fs);
            auto p = neutral(); p.compThresholdDb = -30; p.compRatioIndex = 2; p.compAttackIndex = 2; p.compReleaseIndex = ri;
            c.setParams (p); c.reset();
            std::vector<double> gr (x.size());
            for (size_t i = 0; i < x.size(); ++i) { double l = x.L[i], r = x.R[i]; c.process (&l, &r, 1); gr[i] = c.getCurrentGrDb (0); }
            // time from 80 % to 40 % of the initial GR
            const double g0 = gr[(size_t) fs - 1];
            size_t a = (size_t) fs; while (gr[a] > 0.8 * g0) ++a;
            size_t b = a; while (gr[b] > 0.4 * g0) ++b;
            rate[ri] = 0.4 * g0 / ((double) (b - a) / fs); // dB per second
        }
        check ("Bus comp release steps are ordered (recovery speed)", rate[0] > rate[1] && rate[1] > rate[2] && rate[2] > rate[3],
               fmt ("0.1 s: %.0f dB/s", rate[0]) + fmt (", 0.3 s: %.0f", rate[1]) + fmt (", 0.6 s: %.0f", rate[2]) + fmt (", 1.2 s: %.0f dB/s", rate[3]));
    }
    // auto release is program dependent
    {
        auto recoverMs = [fs] (double burstSec)
        {
            Stereo x = stereoSine (1000.0, -60.0, fs, 0.2);
            append (x, stereoSine (1000.0, -6.0, fs, burstSec));
            append (x, stereoSine (1000.0, -60.0, fs, 6.0));
            mdsp::BusCompressor c; c.prepare (fs);
            auto p = neutral(); p.compThresholdDb = -30; p.compRatioIndex = 1; p.compAttackIndex = 2; p.compReleaseIndex = 4;
            c.setParams (p); c.reset();
            const size_t end = (size_t) ((0.2 + burstSec) * fs);
            double ms = -1;
            for (size_t i = 0; i < x.size(); ++i)
            {
                double l = x.L[i], r = x.R[i]; c.process (&l, &r, 1);
                if (i > end && ms < 0 && c.getCurrentGrDb (0) < 3.0) ms = 1000.0 * (double) (i - end) / fs;
            }
            return ms;
        };
        const double shortB = recoverMs (0.05), longB = recoverMs (3.0);
        check ("Bus comp Auto release: transients recover fast, sustained compression slowly", longB > 3.0 * shortB,
               fmt ("recovery to <3 dB GR: after 50 ms burst %.0f ms", shortB) + fmt (", after 3 s %.0f ms", longB));
    }
    // stereo link
    {
        Stereo x; x.L = sine (1000.0, -6.0, fs, 2.0); x.R = sine (700.0, -30.0, fs, 2.0);
        auto p = neutral(); p.compThresholdDb = -24; p.compRatioIndex = 1; p.compLinkPct = 100;
        auto o1 = runEngine (x, p, fs);
        p.compLinkPct = 0;
        auto o0 = runEngine (x, p, fs);
        const double d1 = rmsDb (o1.R, (size_t) fs) - rmsDb (x.R, (size_t) fs), d0 = rmsDb (o0.R, (size_t) fs) - rmsDb (x.R, (size_t) fs);
        check ("Stereo link 100 %: quiet channel follows the loud channel's GR", d1 < -5.0, fmt ("R change %.2f dB", d1));
        check ("Stereo link 0 %: independent channels", std::abs (d0) < 0.01, fmt ("R change %.3f dB", d0));
    }
    // side-chain HPF
    {
        Stereo x = stereoSine (40.0, -6.0, fs, 2.0);
        auto p = neutral(); p.compThresholdDb = -24; p.compRatioIndex = 1;
        const double a = peakDb (runEngine (x, p, fs).L, (size_t) fs);
        p.compScHpfHz = 200;
        const double b = peakDb (runEngine (x, p, fs).L, (size_t) fs);
        check ("Side-chain HPF 200 Hz reduces compression of 40 Hz", b > a + 6.0, fmt ("out %.2f dB -> ", a) + fmt ("%.2f dB", b));
    }
    // external side-chain (key)
    {
        Stereo prog = stereoSine (1000.0, -30.0, fs, 2.0);
        Stereo key = stereoSine (100.0, -6.0, fs, 2.0);
        auto p = neutral(); p.compThresholdDb = -24; p.compRatioIndex = 1; p.compExternalSc = true;
        const double a = rmsDb (runEngine (prog, p, fs, 512, false, &key).L, (size_t) fs) - rmsDb (prog.L, (size_t) fs);
        p.compExternalSc = false;
        const double b = rmsDb (runEngine (prog, p, fs, 512, false, &key).L, (size_t) fs) - rmsDb (prog.L, (size_t) fs);
        check ("External side-chain keys the compressor", a < -10.0 && std::abs (b) < 0.01, fmt ("with key %.2f dB", a) + fmt (", internal %.3f dB", b));
    }
    // auto gain + mix
    {
        Stereo x = stereoSine (1000.0, -6.0, fs, 2.0);
        auto p = neutral(); p.compThresholdDb = -20; p.compRatioIndex = 1;
        const double a = rmsDb (runEngine (x, p, fs).L, (size_t) fs);
        p.compAutoGain = true;
        const double b = rmsDb (runEngine (x, p, fs).L, (size_t) fs);
        const double expect = mdsp::BusCompressor::autoGainDb (-20.0, 4.0);
        check ("Automatic gain compensation", std::abs ((b - a) - expect) < 0.05, fmt ("+%.2f dB", b - a) + fmt (" (expected %.2f)", expect));
        p.compAutoGain = false; p.compMixPct = 50;
        auto wet = runEngine (x, neutral(), fs); auto p100 = p; p100.compMixPct = 100;
        auto w = runEngine (x, p100, fs), m = runEngine (x, p, fs);
        double e = 0; for (size_t i = (size_t) fs; i < x.size(); ++i) e = std::max (e, std::abs (m.L[i] - 0.5 * (w.L[i] + x.L[i])));
        check ("Mix 50 % = average of dry and compressed", e < 1e-12, fmt ("max err %.2g", e));
    }
}

// =====================================================================================
// 10. Stereo image
// =====================================================================================
static void testStereo()
{
    const double fs = 44100.0;
    auto mix = syntheticMix (fs, 4.0, -1.0);
    Stereo left = mix; std::fill (left.R.begin(), left.R.end(), 0.0);
    for (double ch : { 0.0, 10.0 })
    {
        EngineParams p; p.compThresholdDb = -24; p.compRatioIndex = 1; p.limThresholdDb = -12; p.limCharacter = ch;
        p.clipAmountPct = 70; p.clipHarmonicsPct = 50;
        auto out = runEngine (left, p, fs);
        check ("Stereo: no L->R leakage through all stages, char " + fmt ("%.0f", ch), peakDb (out.R) < -280.0, fmt ("R peak = %.1f dBFS", peakDb (out.R)));
    }
    Stereo pan; pan.L = mix.L; pan.R = mix.L; for (auto& v : pan.R) v *= 0.5;
    for (double ch : { 0.0, 5.0, 10.0 })
    {
        EngineParams p; p.compThresholdDb = -24; p.compRatioIndex = 1; p.limThresholdDb = -12; p.limCharacter = ch; p.clipAmountPct = 60;
        auto out = runEngine (pan, p, fs);
        const double bal = rmsDb (out.L, 4410) - rmsDb (out.R, 4410);
        check ("Stereo: pan position preserved (comp + limiter + clip), char " + fmt ("%.0f", ch), std::abs (bal - 6.0206) < 0.01,
               fmt ("L-R balance = %.4f dB (in 6.0206)", bal));
    }
}

// =====================================================================================
// 12. Robustness, sample rates, automation, monitoring
// =====================================================================================
static void testRobustness()
{
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto mix = syntheticMix (fs, 3.0, -1.0);
        EngineParams p; p.compThresholdDb = -20; p.compRatioIndex = 1; p.compAttackIndex = 0; p.compReleaseIndex = 4;
        p.limThresholdDb = -14; p.limCeilingDb = -0.3; p.limCharacter = 3; p.clipAmountPct = 70; p.clipHarmonicsPct = 40;
        p.ditherBits = mdsp::DitherBits::bits24;
        auto t0 = std::chrono::steady_clock::now();
        auto out = runEngine (mix, p, fs, 1024);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        bool finite = true; for (size_t i = 0; i < out.size(); ++i) if (! std::isfinite (out.L[i]) || ! std::isfinite (out.R[i])) finite = false;
        const double sp = std::max (peakDb (out.L), peakDb (out.R));
        check ("Sample rate " + fmt ("%.1f kHz", fs / 1000) + ": finite, ceiling held, real-time factor", finite && sp <= -0.3 + 1e-4,
               fmt ("peak %.3f dBFS, ", sp) + fmt ("%.1fx real time (all stages, 1 core)", 3.0 / secs));
    }
    {
        const double fs = 48000;
        Stereo x; x.L.assign ((size_t) (2 * fs), 1.0e-310); x.R = x.L;
        auto loud = syntheticMix (fs, 1.0, -1.0);
        x.L.insert (x.L.begin(), loud.L.begin(), loud.L.end()); x.R.insert (x.R.begin(), loud.R.begin(), loud.R.end());
        EngineParams p; p.limThresholdDb = -10; p.clipAmountPct = 50;
        auto t0 = std::chrono::steady_clock::now();
        auto out = runEngine (x, p, fs);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        bool finite = true; for (double v : out.L) if (! std::isfinite (v)) finite = false;
        check ("Denormal tail: finite output, no slowdown", finite && secs < 3.0, fmt ("%.2f s for 3 s of audio", secs));
    }
    {
        const double fs = 48000;
        auto x = stereoSine (200.0, -8.0, fs, 4.0);
        mdsp::MasteringEngine e; EngineParams p; p.compThresholdDb = -20; p.limThresholdDb = -4;
        e.setParams (p); e.prepare (fs, 64); e.setMonitoringEnabled (false); e.reset();
        Buf L = x.L, R = x.R;
        int k = 0;
        for (size_t pos = 0; pos < L.size(); pos += 64, ++k)
        {
            if (k % 15 == 0)
            {
                const int st = k / 15;
                p.inputGainDb = st % 2 ? 3.0 : -3.0;
                p.limThresholdDb = st % 2 ? -12.0 : -2.0;
                p.limCeilingDb = st % 3 == 0 ? -0.5 : -3.0;
                p.compEnabled = st % 5 != 0;
                p.limEnabled = st % 7 != 0;
                p.compRatioIndex = st % 3;
                p.compLinkPct = st % 2 ? 100 : 0;
                p.compMakeupDb = st % 4 ? 0.0 : 2.0;
                p.outputGainDb = st % 2 ? 0.0 : -1.0;
                e.setParams (p);
            }
            e.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (64, L.size() - pos));
        }
        mdsp::Biquad h1, h2; h1.setCoefs (mdsp::BiquadCoefs::highPass (fs, 12000, 0.54)); h2.setCoefs (mdsp::BiquadCoefs::highPass (fs, 12000, 1.31));
        double pk = 0; for (size_t i = 0; i < L.size(); ++i) { const double v = std::abs (h2.process (h1.process (L[i]))); if (i > 12000) pk = std::max (pk, v); }
        check ("Automation stress (gains/threshold/ceiling/bypass/ratio/link every 20 ms): no clicks", mdsp::gainToDb (pk) < -70.0,
               fmt ("peak > 12 kHz = %.1f dBFS", mdsp::gainToDb (pk)));
    }
    {
        const double fs = 48000;
        auto mix = syntheticMix (fs, 12.0, -6.0);
        auto p = maxOnly (5, -18); p.constantGain = true;
        auto out = runEngine (mix, p, fs, 512, true);
        const size_t from = (size_t) (6 * fs);
        Stereo ti, to; ti.L.assign (mix.L.begin() + (long) from, mix.L.end()); ti.R.assign (mix.R.begin() + (long) from, mix.R.end());
        to.L.assign (out.L.begin() + (long) from, out.L.end()); to.R.assign (out.R.begin() + (long) from, out.R.end());
        const double li = integratedLufs (ti, fs), lo = integratedLufs (to, fs);
        check ("Constant gain monitoring matches input loudness", std::abs (lo - li) < 1.0, fmt ("input %.2f LUFS, monitored %.2f", li) + fmt (" (%.2f)", lo));
    }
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
        { "nulls", testEngineNulls }, { "ceiling", testLimiterCeiling }, { "character", testCharacter },
        { "softclip", testSoftClip }, { "distortion", testDistortion }, { "compressor", testCompressor },
        { "stereo", testStereo }, { "dither", testDither }, { "robustness", testRobustness }, { "resampler", testResampler },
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
