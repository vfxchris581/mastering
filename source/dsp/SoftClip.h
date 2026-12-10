// AURUM Master — DSP core: soft-clip stage (runs inside an oversampled block)
//
// Placed after the maximizer, so its input peaks are already at (or below) the ceiling c.
// Amount A (0..6 dB) lowers the clip knee to k = c·10^(-A/20) and a matching make-up
// raises everything below the knee, so peaks come back exactly to the ceiling while the
// body of the signal gets up to A dB denser/louder:
//
//      y = G · k · f(x/k + b) − offset,   f(u) = u / (1 + |u|^n)^(1/n)
//
//  * Shape  -> n = 2 (smooth, round knee) … 12 (firm knee; never a hard corner, to limit aliasing)
//  * Harmonics -> bias b = 0 … 0.35 : symmetric curve = odd harmonics only; bias adds
//    even-order harmonics (the DC this creates is removed by a 1 Hz DC blocker)
//  * G and the offset are computed so that small signals keep unity slope × make-up and the
//    larger polarity peak lands exactly on the ceiling
//  * Stereo-linked: the curve is evaluated on the dominant channel and the resulting
//    instantaneous gain is applied to both channels, so pan positions and the stereo image
//    are preserved exactly.
#pragma once
#include "Common.h"
#include "Filters.h"

namespace mdsp
{
class SoftClipStage
{
public:
    static constexpr double kMaxAmountDb = 6.0;

    void prepare (double osRate)
    {
        for (auto& d : dc) d.prepare (osRate, 1.0);
        dirty = true;
        amount.reset (osRate, 0.03, 0.0); shape.reset (osRate, 0.03, 0.3); harm.reset (osRate, 0.03, 0.0);
        ceil.reset (osRate, 0.05, 0.89);
    }
    void reset() noexcept
    {
        for (auto& d : dc) d.reset();
        amount.snapToTarget(); shape.snapToTarget(); harm.snapToTarget(); ceil.snapToTarget();
    }
    void setParams (double ceilingLin, double amount01, double shape01, double harmonics01) noexcept
    {
        ceil.setTarget (ceilingLin);
        amount.setTarget (clampv (amount01, 0.0, 1.0));
        shape.setTarget (clampv (shape01, 0.0, 1.0));
        harm.setTarget (clampv (harmonics01, 0.0, 1.0));
    }
    bool isActive() const noexcept { return amount.getTarget() > 0.0 || amount.isSmoothing(); }

    static inline double curve (double u, double n) noexcept
    {
        const double a = std::abs (u);
        const double y = a / std::pow (1.0 + std::pow (a, n), 1.0 / n);
        return u < 0 ? -y : y;
    }

    /** Processes oversampled stereo buffers in place. Returns the largest peak reduction (dB). */
    double process (double* L, double* R, int n) noexcept
    {
        double maxRed = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const bool changing = dirty || amount.isSmoothing() || shape.isSmoothing() || harm.isSmoothing() || ceil.isSmoothing();
            const double a01 = amount.next(), sh = shape.next(), hm = harm.next(), c = ceil.next();
            if (a01 <= 0.0) { L[i] = dc[0].process (L[i]); R[i] = dc[1].process (R[i]); dirty = true; continue; }
            if (changing || (i & 31) == 0)
            {
                // derived curve constants (recomputed while parameters glide)
                const double Adb = a01 * kMaxAmountDb;
                k = c * dbToGain (-Adb);
                nn = 2.0 + 10.0 * sh * sh;
                b = 0.35 * hm;
                fb = curve (b, nn);
                const double h = 1.0e-4; // slope of f at b -> unity small-signal gain before make-up
                slope = (curve (b + h, nn) - curve (b - h, nn)) / (2.0 * h);
                const double umax = c / k; // ceiling in knee units
                const double pos = (curve (umax + b, nn) - fb) / slope, neg = (fb - curve (-umax + b, nn)) / slope;
                G = c / (k * std::max (pos, neg)); // the larger polarity lands on the ceiling
                dirty = false;
            }
            const double xl = L[i], xr = R[i];
            const double xd = std::abs (xl) >= std::abs (xr) ? xl : xr;
            double g = G;
            if (std::abs (xd) > 1.0e-15)
            {
                const double yd = G * k * (curve (xd / k + b, nn) - fb) / slope;
                g = yd / xd;
            }
            const double yl = dc[0].process (xl * g), yr = dc[1].process (xr * g);
            L[i] = yl; R[i] = yr;
            const double ax = std::abs (xd), ay = std::abs (xd * g);
            if (ax > 1.0e-6 && ay > 0.0 && ax * G > ay) maxRed = std::max (maxRed, 20.0 * std::log10 (ax * G / ay));
        }
        return maxRed;
    }

private:
    bool dirty = true;
    double k = 1, nn = 2, b = 0, fb = 0, slope = 1, G = 1;
    DcBlocker dc[2];
    LinearSmoother amount, shape, harm, ceil;
};

} // namespace mdsp
