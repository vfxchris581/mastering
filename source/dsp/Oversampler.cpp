#include "Oversampler.h"

namespace mdsp
{
double besselI0 (double x) noexcept
{
    double sum = 1.0, term = 1.0;
    const double hx = 0.5 * x;
    for (int k = 1; k < 64; ++k)
    {
        term *= (hx / k) * (hx / k);
        sum += term;
        if (term < sum * 1.0e-17) break;
    }
    return sum;
}

std::vector<double> designHalfBand (int N, double stopbandDb)
{
    const double beta = stopbandDb > 50.0 ? 0.1102 * (stopbandDb - 8.7)
                                          : 0.5842 * std::pow (stopbandDb - 21.0, 0.4) + 0.07886 * (stopbandDb - 21.0);
    const int c = (N - 1) / 2;
    std::vector<double> h ((size_t) N, 0.0);
    const double i0b = besselI0 (beta);
    double sum = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const int n = i - c;
        double s;
        if (n == 0) s = 0.5;
        else if ((n & 1) == 0) s = 0.0; // exact zeros of the half-band
        else s = std::sin (kPi * n * 0.5) / (kPi * n);
        const double r = (double) n / (double) c;
        const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
        h[(size_t) i] = s * w;
        sum += h[(size_t) i];
    }
    for (auto& v : h) v /= sum;
    return h;
}

void HalfBandStage::prepare (const std::vector<double>& taps, int)
{
    h = taps;
    for (int p = 0; p < 2; ++p)
    {
        ph[p].clear();
        for (size_t j = (size_t) p; j < h.size(); j += 2)
            if (h[j] != 0.0) ph[p].push_back ({ (int) (j / 2), h[j] });
    }
    histLen = (int) (h.size() + 1) / 2 + 1;
    upHist.assign ((size_t) histLen * 2, 0.0);
    dnHistEven.assign ((size_t) histLen * 2, 0.0);
    dnHistOdd.assign ((size_t) histLen * 2, 0.0);
    reset();
}

void HalfBandStage::reset() noexcept
{
    std::fill (upHist.begin(), upHist.end(), 0.0);
    std::fill (dnHistEven.begin(), dnHistEven.end(), 0.0);
    std::fill (dnHistOdd.begin(), dnHistOdd.end(), 0.0);
    upPos = dnPos = 0;
}

// History buffers are "double-written" so that hist[pos .. pos+histLen) is always a
// contiguous view of the most recent histLen samples, newest first.
static inline void pushHist (std::vector<double>& hist, int& pos, int len, double x) noexcept
{
    pos = (pos == 0 ? len : pos) - 1;
    hist[(size_t) pos] = x;
    hist[(size_t) (pos + len)] = x;
}

template <typename TapVec>
static inline double dot (const double* a, const TapVec& taps) noexcept
{
    double acc = 0.0;
    for (const auto& t : taps) acc += a[t.idx] * t.c;
    return acc;
}

void HalfBandStage::upsample (const double* in, double* out, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        pushHist (upHist, upPos, histLen, in[i]);
        const double* hp = upHist.data() + upPos;
        out[2 * i]     = 2.0 * dot (hp, ph[0]);
        out[2 * i + 1] = 2.0 * dot (hp, ph[1]);
    }
}

void HalfBandStage::downsample (const double* in, double* out, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        pushHist (dnHistEven, dnPos, histLen, in[2 * i]);
        // odd history holds o[n-1], o[n-2], ... at the same index base
        const double* he = dnHistEven.data() + dnPos;
        const double* ho = dnHistOdd.data() + dnPos;
        out[i] = dot (he, ph[0]) + dot (ho, ph[1]);
        // now store o[n] so that at the next step it is at offset 0 (o[n+1-1])
        int tmp = dnPos;
        // odd history is indexed with the same position as even; write o[n] into the slot
        // that becomes offset 0 after the next pushHist on the even buffer.
        tmp = (tmp == 0 ? histLen : tmp) - 1;
        dnHistOdd[(size_t) tmp] = in[2 * i + 1];
        dnHistOdd[(size_t) (tmp + histLen)] = in[2 * i + 1];
    }
}

void Oversampler::prepare (int f, int maxBlockSize)
{
    factor = (f >= 8) ? 8 : (f >= 4) ? 4 : (f >= 2 ? 2 : 1);
    numStages = factor == 8 ? 3 : factor == 4 ? 2 : (factor == 2 ? 1 : 0);
    maxBlock = maxBlockSize;
    static const std::vector<double> h1 = designHalfBand (171, 120.0); // up+down: 85 base samples
    static const std::vector<double> h2 = designHalfBand (33, 120.0);  // up+down:  8 base samples
    static const std::vector<double> h3 = designHalfBand (25, 120.0);  // up+down:  3 base samples
    for (int ch = 0; ch < 4; ++ch)
    {
        bufL[ch].assign ((size_t) (maxBlock << ch) + 4, 0.0);
        bufR[ch].assign ((size_t) (maxBlock << ch) + 4, 0.0);
    }
    const std::vector<double>* hs[3] = { &h1, &h2, &h3 };
    latency = 0;
    for (int s = 0; s < numStages; ++s)
    {
        stL[s].prepare (*hs[s], maxBlock << s);
        stR[s].prepare (*hs[s], maxBlock << s);
        latency += (int) (hs[s]->size() - 1) / (2 << s); // up+down at rate 2^(s+1) -> base samples
    }
    reset();
}

void Oversampler::reset() noexcept
{
    for (int s = 0; s < 3; ++s) { stL[s].reset(); stR[s].reset(); }
}

void Oversampler::up (const double* inL, const double* inR, int n) noexcept
{
    std::copy (inL, inL + n, bufL[0].begin());
    std::copy (inR, inR + n, bufR[0].begin());
    int len = n;
    for (int s = 0; s < numStages; ++s)
    {
        stL[s].upsample (bufL[s].data(), bufL[s + 1].data(), len);
        stR[s].upsample (bufR[s].data(), bufR[s + 1].data(), len);
        len *= 2;
    }
}

void Oversampler::down (double* outL, double* outR, int n) noexcept
{
    int len = n << numStages;
    for (int s = numStages - 1; s >= 0; --s)
    {
        len /= 2;
        stL[s].downsample (bufL[s + 1].data(), bufL[s].data(), len);
        stR[s].downsample (bufR[s + 1].data(), bufR[s].data(), len);
    }
    std::copy (bufL[0].begin(), bufL[0].begin() + n, outL);
    std::copy (bufR[0].begin(), bufR[0].begin() + n, outR);
}

} // namespace mdsp
