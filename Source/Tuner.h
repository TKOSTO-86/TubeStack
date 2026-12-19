#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace tube
{
/** Chromatic tuner. The audio thread only pushes samples into a ring buffer; pitch detection (YIN)
    runs on the UI thread. */
class Tuner
{
public:
    struct Result { bool valid = false; float freq = 0; int midi = 0; float cents = 0; };

    void setSampleRate (double sr) { fs = sr; }

    void push (const float* x, int n) noexcept
    {
        size_t w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { ring[w] = x[i]; w = (w + 1) & (kSize - 1); }
        writePos.store (w, std::memory_order_release);
    }

    /** a4 = reference pitch (e.g. 440). Call from the UI thread. */
    Result detect (float a4)
    {
        Result r;
        const int tauMax = (int) (fs / 28.0), tauMin = std::max (2, (int) (fs / 700.0)), W = 2048;
        const int N = W + tauMax;
        if (N >= (int) kSize) return r;
        buf.resize ((size_t) N);
        const size_t w = writePos.load (std::memory_order_acquire);
        double energy = 0;
        for (int i = 0; i < N; ++i)
        {
            const float v = ring[(w + kSize - (size_t) N + (size_t) i) & (kSize - 1)];
            buf[(size_t) i] = v;
            if (i >= N - W) energy += (double) v * v;
        }
        if (std::sqrt (energy / W) < 0.004) return r;

        d.assign ((size_t) tauMax + 1, 0.f);
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            double sum = 0;
            for (int j = 0; j < W; ++j) { const double diff = (double) buf[(size_t) j] - buf[(size_t) (j + tau)]; sum += diff * diff; }
            d[(size_t) tau] = (float) sum;
        }
        // cumulative mean normalised difference
        double running = 0; d[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += d[(size_t) tau];
            d[(size_t) tau] = tau < tauMin ? 1.f : (running > 0 ? (float) (d[(size_t) tau] * tau / running) : 1.f);
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (d[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau; break;
            }
        }
        if (best < 0) return r;
        float tauF = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1], den = a - 2 * b + c;
            if (std::abs (den) > 1e-9f) tauF += 0.5f * (a - c) / den;
        }
        const float f = (float) (fs / tauF);
        if (f < 25.f || f > 800.f) return r;
        const double midiF = 69.0 + 12.0 * std::log2 ((double) f / (double) a4);
        r.valid = true; r.freq = f; r.midi = (int) std::lround (midiF); r.cents = (float) ((midiF - r.midi) * 100.0);
        return r;
    }

    static std::string noteName (int midi)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return std::string (n[((midi % 12) + 12) % 12]) + std::to_string (midi / 12 - 1);
    }

private:
    static constexpr size_t kSize = 16384;
    std::array<float, kSize> ring {};
    std::atomic<size_t> writePos { 0 };
    std::vector<float> buf, d;
    double fs = 48000.0;
};
} // namespace tube
