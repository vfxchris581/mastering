// AURUM Master — DSP core: saturation engine and transient-aware peak clipper
//
// Both stages run at the oversampled rate (see MasteringEngine) to keep aliasing
// out of the audio band.
#pragma once
#include "Common.h"
#include "Filters.h"

namespace mdsp
{
/** Level-referenced harmonic saturator.
    f(x) = r * (tanh(x/r + b) - tanh(b)) / sech^2(b),   y = G * f(x),  G = c / f(c)
    * r (the "knee" level) is set relative to the output ceiling c by Drive:
      Drive 0 % -> 6 dB above the ceiling, 100 % -> 6 dB below the ceiling
    * the make-up G maps a signal at ceiling level back to the ceiling, so Drive increases
      density (quiet parts rise, peaks are rounded) instead of simply lowering the level;
      the limiter that follows then has less peak energy to remove
    * b (bias) adds even harmonics; a DC blocker removes the resulting offset
    * Saturation amount is a wet/dry blend of the shaped signal (phase-coherent, both at OS rate).
    * stereo-linked: image and pan positions are preserved exactly. */
class Saturator
{
public:
    void prepare (double osRate)
    {
        fs = osRate;
        for (auto& d : dc) d.prepare (fs, 4.0);
        ref.reset (fs, 0.05, 1.0); bias.reset (fs, 0.05, 0.0); mix.reset (fs, 0.05, 0.0);
    }
    void reset() noexcept { for (auto& d : dc) d.reset(); ref.snapToTarget(); bias.snapToTarget(); mix.snapToTarget(); }
    void setParams (double ceilingLin, double drive01, double bias01, double amount01) noexcept
    {
        ceil = ceilingLin;
        ref.setTarget (ceilingLin * dbToGain (6.0 - 12.0 * clampv (drive01, 0.0, 1.0)));
        bias.setTarget (clampv (bias01, 0.0, 0.5));
        mix.setTarget (clampv (amount01, 0.0, 1.0));
    }
    bool isActive() const noexcept { return mix.getTarget() > 0.0 || mix.isSmoothing(); }

    void process (double* L, double* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const double r = ref.next(), b = bias.next(), m = mix.next();
            const double tb = std::tanh (b), norm = 1.0 / (1.0 - tb * tb);
            const double G = ceil / (r * (std::tanh (ceil / r + b) - tb) * norm);
            // Stereo-linked: the curve is evaluated on the dominant channel and the resulting
            // instantaneous gain is applied to both, so the L/R ratio (pan position, image)
            // is preserved exactly at every sample.
            const double xl = L[i], xr = R[i];
            const double xd = std::abs (xl) >= std::abs (xr) ? xl : xr;
            double g = 1.0;
            if (std::abs (xd) > 1.0e-12) g = G * r * (std::tanh (xd / r + b) - tb) * norm / xd;
            const double yl = dc[0].process (xl * g), yr = dc[1].process (xr * g);
            L[i] += m * (yl - L[i]);
            R[i] += m * (yr - R[i]);
        }
    }
private:
    double fs = 192000, ceil = 0.9;
    DcBlocker dc[2];
    LinearSmoother ref, bias, mix;
};

/** Soft clipper mapping peaks up to m = c * 10^(A/20) smoothly below the ceiling c.
    Identity below the knee start a = 2c - m, then  y = a + (c - a) * tanh((|x| - a) / (c - a)):
    slope 1 and curvature 0 at the knee (C2-continuous), monotonic, asymptotic to c, so it
    never produces a hard corner (harmonics decay fast -> low aliasing at the OS rate).
    With A == 0 it degenerates to a clamp at the ceiling (safety only). */
struct SoftClipper
{
    /** c = ceiling (linear), m = c * 10^(A/20) (linear, >= c) */
    static inline double process (double x, double c, double m) noexcept
    {
        const double ax = std::abs (x);
        if (m <= c * 1.000001) return ax > c ? (x < 0 ? -c : c) : x;
        const double a = c * 2.0 - m;
        if (ax <= a) return x;
        const double y = a + (c - a) * std::tanh ((ax - a) / (c - a));
        return x < 0 ? -y : y;
    }
    static constexpr double kMaxAllowanceDb = 4.0;
};

} // namespace mdsp
