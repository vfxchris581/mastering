// AURUM Master — measurement utilities for the automated audio test-suite
#pragma once
#include "../source/dsp/Common.h"
#include "../source/dsp/Resampler.h"
#include "../source/dsp/Oversampler.h" // besselI0 (libc++ has no std::cyl_bessel_i)
#include <complex>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

namespace test
{
using Buf = std::vector<double>;
struct Stereo { Buf L, R; size_t size() const { return L.size(); } };

// ------------------------------------------------------------------ generators
inline Buf sine (double f, double ampDb, double fs, double seconds, double phase = 0.0)
{
    Buf b ((size_t) std::lround (seconds * fs));
    const double a = mdsp::dbToGain (ampDb);
    for (size_t i = 0; i < b.size(); ++i) b[i] = a * std::sin (mdsp::kTwoPi * f * (double) i / fs + phase);
    return b;
}
inline Stereo stereoSine (double f, double ampDb, double fs, double seconds)
{
    Stereo s; s.L = sine (f, ampDb, fs, seconds); s.R = s.L; return s;
}
inline void append (Stereo& a, const Stereo& b)
{
    a.L.insert (a.L.end(), b.L.begin(), b.L.end());
    a.R.insert (a.R.end(), b.R.begin(), b.R.end());
}
/** Pink noise (Paul Kellet's refined filter), normalised to the given RMS (dBFS). */
inline Buf pinkNoise (double fs, double seconds, double rmsDb, uint32_t seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> nd (0.0, 1.0);
    Buf b ((size_t) std::lround (seconds * fs));
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for (auto& v : b)
    {
        const double w = nd (rng);
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        v = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362; b6 = w * 0.115926;
    }
    double ms = 0; for (double v : b) ms += v * v; ms /= (double) b.size();
    const double g = mdsp::dbToGain (rmsDb) / std::sqrt (ms);
    for (auto& v : b) v *= g;
    return b;
}

/** Synthetic mix: kick, snare, hats, bass, pad – realistic crest factors and stereo
    content (hats and pad are panned/decorrelated). Peak-normalised to peakDb. */
inline Stereo syntheticMix (double fs, double seconds, double peakDb, uint32_t seed = 7)
{
    const size_t N = (size_t) std::lround (seconds * fs);
    Stereo s; s.L.assign (N, 0.0); s.R.assign (N, 0.0);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> ud (-1.0, 1.0);
    const double beat = 60.0 / 120.0;
    for (size_t i = 0; i < N; ++i)
    {
        const double t = (double) i / fs;
        const double tb = std::fmod (t, beat), t2 = std::fmod (t, 2 * beat), t8 = std::fmod (t, beat / 2);
        // kick on every beat: pitch-dropping sine + click
        const double kick = 0.9 * std::sin (mdsp::kTwoPi * (48.0 * tb + 120.0 / 40.0 * (1 - std::exp (-tb * 40.0)))) * std::exp (-tb * 7.0)
                          + 0.25 * std::exp (-tb * 900.0) * ud (rng);
        // snare on 2 and 4
        const double tsn = std::fmod (t + beat, 2 * beat);
        const double sn = 0.5 * std::exp (-tsn * 22.0) * ud (rng) + 0.35 * std::sin (mdsp::kTwoPi * 185.0 * tsn) * std::exp (-tsn * 30.0);
        // hats on eighths (decorrelated stereo)
        const double hl = 0.12 * std::exp (-t8 * 80.0) * ud (rng);
        const double hr = 0.12 * std::exp (-t8 * 80.0) * ud (rng);
        // bass: saw-ish, follows a 4-note pattern
        static const double notes[4] = { 55.0, 55.0, 65.41, 49.0 };
        const double bf = notes[(size_t) (t / (2 * beat)) % 4];
        double bass = 0; for (int h = 1; h <= 8; ++h) bass += std::sin (mdsp::kTwoPi * bf * h * t) / h;
        bass *= 0.18 * (0.6 + 0.4 * std::exp (-t2 * 3.0));
        // pad: chord, slightly detuned between channels
        const double padL = 0.06 * (std::sin (mdsp::kTwoPi * 220.0 * t) + std::sin (mdsp::kTwoPi * 277.18 * t) + std::sin (mdsp::kTwoPi * 329.63 * t));
        const double padR = 0.06 * (std::sin (mdsp::kTwoPi * 220.7 * t) + std::sin (mdsp::kTwoPi * 277.9 * t) + std::sin (mdsp::kTwoPi * 330.4 * t));
        s.L[i] = kick + sn + hl + bass + padL;
        s.R[i] = kick + sn + hr + bass + padR;
    }
    double pk = 0; for (size_t i = 0; i < N; ++i) pk = std::max ({ pk, std::abs (s.L[i]), std::abs (s.R[i]) });
    const double g = mdsp::dbToGain (peakDb) / pk;
    for (size_t i = 0; i < N; ++i) { s.L[i] *= g; s.R[i] *= g; }
    return s;
}

// ------------------------------------------------------------------ measurements
inline double peakDb (const Buf& b, size_t from = 0)
{
    double p = 0; for (size_t i = from; i < b.size(); ++i) p = std::max (p, std::abs (b[i]));
    return mdsp::gainToDb (p, -400.0);
}
inline double rmsDb (const Buf& b, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, b.size());
    double s = 0; for (size_t i = from; i < to; ++i) s += b[i] * b[i];
    return mdsp::powerToDb (s / (double) std::max<size_t> (1, to - from), -400.0);
}
/** Reference inter-sample peak: 16x band-limited reconstruction (120 dB sinc). */
inline double referenceTruePeakDb (const Buf& b, double, size_t from = 0)
{
    // Band-limited reconstruction (Kaiser beta 14 windowed sinc, +-128 taps, cutoff = Nyquist)
    // evaluated at 16 sub-sample positions in every interval whose end-points are within
    // 6 dB of the sample peak (an inter-sample peak cannot exceed its neighbours by more
    // than that for programme material). Independent from the plug-in's own detector.
    constexpr int H = 128, OS = 16;
    static std::vector<double> table;
    if (table.empty())
    {
        table.resize ((size_t) (H * OS + 1));
        const double beta = 14.0, i0b = mdsp::besselI0 (beta);
        for (int k = 0; k <= H * OS; ++k)
        {
            const double u = (double) k / OS;
            const double s = k == 0 ? 1.0 : std::sin (mdsp::kPi * u) / (mdsp::kPi * u);
            const double r = u / (H + 0.5);
            table[(size_t) k] = s * mdsp::besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
        }
    }
    double sp = 0; for (size_t i = from; i < b.size(); ++i) sp = std::max (sp, std::abs (b[i]));
    const double thr = sp * 0.5;
    double p = sp;
    for (size_t i = from + H; i + H + 1 < b.size(); ++i)
    {
        if (std::max (std::abs (b[i]), std::abs (b[i + 1])) < thr) continue;
        for (int f = 1; f < OS; ++f)
        {
            double acc = 0.0;
            for (int k = -H + 1; k <= H; ++k)
            {
                const int pos = k * OS - f; // distance (in 1/OS samples) from evaluation point to sample i+k
                acc += b[(size_t) ((long) i + k)] * table[(size_t) std::abs (pos)];
            }
            p = std::max (p, std::abs (acc));
        }
    }
    return mdsp::gainToDb (p, -400.0);
}

inline void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * mdsp::kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
/** Power spectrum (Kaiser beta=20 window, ~-180 dB side-lobes) of N samples from `from`. */
inline Buf powerSpectrum (const Buf& b, size_t from, size_t N)
{
    std::vector<std::complex<double>> a (N);
    const double beta = 20.0, i0b = mdsp::besselI0 (beta);
    for (size_t i = 0; i < N; ++i)
    {
        const double r = 2.0 * (double) i / (double) (N - 1) - 1.0;
        const double w = mdsp::besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
        a[i] = b[from + i] * w;
    }
    fft (a);
    Buf p (N / 2);
    for (size_t i = 0; i < N / 2; ++i) p[i] = std::norm (a[i]);
    return p;
}
/** THD+N relative to the fundamental (dB), measured below maxHz. */
inline double thdnDb (const Buf& b, double fs, double f0, size_t from, size_t N = 65536, double maxHz = 20000.0)
{
    const auto p = powerSpectrum (b, from, N);
    const double binHz = fs / (double) N;
    const int f0bin = (int) std::lround (f0 / binHz);
    const int w = 14;
    double fund = 0, rest = 0;
    for (int i = 2; i < (int) p.size() && i * binHz <= maxHz; ++i)
    {
        if (std::abs (i - f0bin) <= w) fund += p[(size_t) i];
        else if (i * binHz > 10.0) rest += p[(size_t) i];
    }
    return mdsp::powerToDb (rest / fund, -400.0);
}
/** Power of non-harmonic components (aliasing) relative to the fundamental (dB). */
inline double nonHarmonicDb (const Buf& b, double fs, double f0, size_t from, size_t N = 65536, double maxHz = 20000.0)
{
    const auto p = powerSpectrum (b, from, N);
    const double binHz = fs / (double) N;
    const int w = 14;
    double fund = 0, rest = 0;
    for (int i = 2; i < (int) p.size() && i * binHz <= maxHz; ++i)
    {
        const double f = i * binHz;
        const double h = f / f0;
        const int hn = (int) std::lround (h);
        const bool nearHarm = hn >= 1 && std::abs (f - hn * f0) <= w * binHz;
        if (hn == 1 && nearHarm) fund += p[(size_t) i];
        else if (! nearHarm && f > 20.0) rest += p[(size_t) i];
    }
    return mdsp::powerToDb (rest / fund, -400.0);
}

// ------------------------------------------------------------------ tiny test runner
struct Result { std::string name; bool pass; std::string detail; };
inline std::vector<Result>& results() { static std::vector<Result> r; return r; }
inline std::string fmt (const char* f, double v) { char b[128]; std::snprintf (b, sizeof b, f, v); return b; }

inline bool check (const std::string& name, bool cond, const std::string& detail)
{
    results().push_back ({ name, cond, detail });
    std::printf ("[%s] %-62s %s\n", cond ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    std::fflush (stdout);
    return cond;
}
} // namespace test
