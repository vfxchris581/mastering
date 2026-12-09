// AURUM Master — DSP core: word-length reduction with TPDF dither and noise shaping
//
// Error-feedback quantiser:  w = x - sum(h_k e[n-k]);  y = Q(w + d);  e = y - w
// so the total error (dither + quantisation) is shaped by NTF(z) = 1 - sum(h_k z^-k).
//   none   : white TPDF (NTF = 1)
//   flat   : gentle first-order tilt, NTF = 1 - 0.5 z^-1 (-3.5 dB LF, +3.5 dB at Nyquist)
//   normal : 44.1/48 kHz – 3-tap E-weighted psychoacoustic filter (Wannamaker)
//            >50 kHz     – NTF = (1 - z^-1)^2 (noise moved above the audio band)
//   ultra  : 44.1/48 kHz – 9-tap F-weighted psychoacoustic filter (Wannamaker)
//            >50 kHz     – NTF = (1 - z^-1)^3
// The output is exactly on the target integer grid (value = k / 2^(bits-1)), clamped
// to the legal range. TPDF amplitude is ±1 LSB (2 LSB peak-to-peak), which renders
// the quantisation error's first two moments independent of the signal.
#pragma once
#include "Common.h"
#include "EngineParams.h"

namespace mdsp
{
class Dither
{
public:
    void prepare (double sampleRate) { fs = sampleRate; configure(); reset(); }
    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c) for (auto& v : err[c]) v = 0.0;
        pos = 0;
    }
    void setMode (DitherBits b, NoiseShape s) noexcept
    {
        if (b != bits || s != shape) { bits = b; shape = s; configure(); reset(); }
    }
    bool isActive() const noexcept { return bits != DitherBits::off; }
    int getBitDepth() const noexcept { return bits == DitherBits::bits16 ? 16 : (bits == DitherBits::bits24 ? 24 : 0); }

    void process (double* L, double* R, int n) noexcept
    {
        if (bits == DitherBits::off) return;
        const double scale = bits == DitherBits::bits16 ? 32768.0 : 8388608.0;
        const double inv = 1.0 / scale;
        const double maxQ = scale - 1.0, minQ = -scale;
        double* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                double fb = 0.0;
                for (int k = 0; k < order; ++k) fb += h[k] * err[c][(pos - 1 - k) & 15];
                const double w = ch[c][i] * scale - fb;                 // in LSB units
                const double d = (nextUniform (c) - nextUniform (c));   // TPDF, ±1 LSB
                double q = std::floor (w + d + 0.5);
                q = clampv (q, minQ, maxQ);
                // keep the feedback loop bounded if the clamp engaged (prevents limit cycles)
                err[c][pos & 15] = clampv (q - w, -8.0, 8.0);
                ch[c][i] = q * inv;
            }
            pos = (pos + 1) & 15;
        }
    }

private:
    void configure() noexcept
    {
        order = 0;
        auto set = [this] (std::initializer_list<double> c) { order = 0; for (double v : c) h[order++] = v; };
        const bool hiRate = fs > 50000.0;
        switch (shape)
        {
            case NoiseShape::none:   order = 0; break;
            case NoiseShape::flat:   set ({ 0.5 }); break;
            case NoiseShape::normal: if (hiRate) set ({ 2.0, -1.0 }); else set ({ 1.623, -0.982, 0.109 }); break;
            case NoiseShape::ultra:  if (hiRate) set ({ 3.0, -3.0, 1.0 });
                                     else set ({ 2.412, -3.370, 3.937, -4.174, 3.353, -2.205, 1.281, -0.569, 0.0847 });
                                     break;
        }
    }
    /** xorshift64* -> uniform in [0,1) — fast, allocation-free, independent per channel */
    inline double nextUniform (int c) noexcept
    {
        uint64_t x = rng[c];
        x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
        rng[c] = x;
        return (double) ((x * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0);
    }

    double fs = 48000;
    DitherBits bits = DitherBits::off;
    NoiseShape shape = NoiseShape::normal;
    double h[16] {};
    int order = 0;
    double err[2][16] {};
    int pos = 0;
    uint64_t rng[2] { 0x9E3779B97F4A7C15ull, 0xD1B54A32D192ED03ull };
};

} // namespace mdsp
