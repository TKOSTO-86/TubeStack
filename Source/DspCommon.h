#pragma once
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <array>
#include <complex>
#include <memory>

namespace tube
{
constexpr double kPi = 3.14159265358979323846;

inline float fastTanh (float x) noexcept
{
    if (x >  3.0f) return  1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float dbToLin (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

/** Asymmetric triode-style stage (bias shifts the operating point -> even harmonics). */
inline float triode (float x, float bias) noexcept { return fastTanh (x + bias) - fastTanh (bias); }

//==============================================================================
/** RBJ biquad (double precision, no allocation, safe to retune while running). */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    inline float process (float xf) noexcept
    {
        const double x = xf;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() noexcept { z1 = z2 = 0; }

    /** magnitude response at frequency f (Hz) */
    double magnitude (double f, double fs) const noexcept
    {
        const double w = 2.0 * kPi * f / fs;
        const std::complex<double> z1i = std::polar (1.0, -w), z2i = std::polar (1.0, -2.0 * w);
        return std::abs ((b0 + b1 * z1i + b2 * z2i) / (1.0 + a1 * z1i + a2 * z2i));
    }

    void setLowPass (double fs, double f, double q) noexcept
    {   C c (fs, f, q);
        set ((1 - c.cw) * 0.5, 1 - c.cw, (1 - c.cw) * 0.5, 1 + c.alpha, -2 * c.cw, 1 - c.alpha); }

    void setHighPass (double fs, double f, double q) noexcept
    {   C c (fs, f, q);
        set ((1 + c.cw) * 0.5, -(1 + c.cw), (1 + c.cw) * 0.5, 1 + c.alpha, -2 * c.cw, 1 - c.alpha); }

    void setPeak (double fs, double f, double q, double gainDb) noexcept
    {   C c (fs, f, q);
        const double A = std::pow (10.0, gainDb / 40.0);
        set (1 + c.alpha * A, -2 * c.cw, 1 - c.alpha * A, 1 + c.alpha / A, -2 * c.cw, 1 - c.alpha / A); }

    void setLowShelf (double fs, double f, double q, double gainDb) noexcept
    {   C c (fs, f, q);
        const double A = std::pow (10.0, gainDb / 40.0), beta = 2.0 * std::sqrt (A) * c.alpha;
        set (A * ((A + 1) - (A - 1) * c.cw + beta), 2 * A * ((A - 1) - (A + 1) * c.cw),
             A * ((A + 1) - (A - 1) * c.cw - beta), (A + 1) + (A - 1) * c.cw + beta,
             -2 * ((A - 1) + (A + 1) * c.cw), (A + 1) + (A - 1) * c.cw - beta); }

    void setHighShelf (double fs, double f, double q, double gainDb) noexcept
    {   C c (fs, f, q);
        const double A = std::pow (10.0, gainDb / 40.0), beta = 2.0 * std::sqrt (A) * c.alpha;
        set (A * ((A + 1) + (A - 1) * c.cw + beta), -2 * A * ((A - 1) + (A + 1) * c.cw),
             A * ((A + 1) + (A - 1) * c.cw - beta), (A + 1) - (A - 1) * c.cw + beta,
             2 * ((A - 1) - (A + 1) * c.cw), (A + 1) - (A - 1) * c.cw - beta); }

private:
    struct C
    {
        double cw, alpha;
        C (double fs, double f, double q)
        {
            f = std::clamp (f, 10.0, fs * 0.45);
            const double w0 = 2.0 * kPi * f / fs;
            cw = std::cos (w0);
            alpha = std::sin (w0) / (2.0 * q);
        }
    };
    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2) noexcept
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }
};

/** Zero-delay-feedback state variable filter (low / band / high outputs). */
struct SVF
{
    double ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;

    void set (double fs, double fc, double q) noexcept
    {
        fc = std::clamp (fc, 10.0, fs * 0.45);
        const double g = std::tan (kPi * fc / fs);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    /** bpNorm has unity gain at the centre frequency. */
    inline void process (float x, float& lp, float& bpNorm, float& hp) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;  ic2 = 2 * v2 - ic2;
        lp = (float) v2;  bpNorm = (float) (k * v1);  hp = (float) (x - k * v1 - v2);
    }
    void reset() noexcept { ic1 = ic2 = 0; }
};

struct DCBlock
{
    float x1 = 0, y1 = 0, R = 0.999f;
    void setCutoff (double fs, double fc) noexcept { R = (float) std::exp (-2.0 * kPi * fc / fs); }
    inline float process (float x) noexcept { const float y = x - x1 + R * y1; x1 = x; y1 = y; return y; }
    void reset() noexcept { x1 = y1 = 0; }
};

struct OnePoleLP
{
    float a = 0.1f, z = 0;
    void setCutoff (double fs, double fc) noexcept { a = 1.0f - (float) std::exp (-2.0 * kPi * fc / fs); }
    inline float process (float x) noexcept { z += a * (x - z); return z; }
    void reset() noexcept { z = 0; }
};

struct EnvFollower
{
    float env = 0, atk = 0.01f, rel = 0.001f;
    void set (double fs, double atkMs, double relMs) noexcept
    {
        atk = 1.0f - (float) std::exp (-1.0 / (atkMs * 0.001 * fs));
        rel = 1.0f - (float) std::exp (-1.0 / (relMs * 0.001 * fs));
    }
    inline float process (float x) noexcept
    {
        const float m = std::abs (x);
        env += (m > env ? atk : rel) * (m - env);
        return env;
    }
    void reset() noexcept { env = 0; }
};

struct DelayLine
{
    std::vector<float> buf { 8, 0.0f };
    int w = 0;
    void init (int n) { buf.assign ((size_t) std::max (n, 4) + 4, 0.0f); w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) noexcept { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    /** delay in samples (>= 1), linear interpolation */
    inline float read (float delay) const noexcept
    {
        const int size = (int) buf.size();
        delay = std::clamp (delay, 1.0f, (float) (size - 3));
        float p = (float) w - delay;
        if (p < 0) p += (float) size;
        int i0 = (int) p;
        const float f = p - (float) i0;
        if (i0 >= size) i0 -= size;
        int i1 = i0 + 1; if (i1 >= size) i1 = 0;
        return buf[(size_t) i0] * (1.0f - f) + buf[(size_t) i1] * f;
    }
};
} // namespace tube
