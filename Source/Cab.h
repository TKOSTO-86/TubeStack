#pragma once
#include "DspCommon.h"

namespace tube
{
/** Procedural cabinet + microphone model (parametric EQ curves; no impulse responses needed). */
struct Pk { float f, q, g; };
struct CabModel { const char* name; float hp, lp; Pk pk[5]; };
struct MicModel { const char* name; float hp, lp; Pk pk[3]; };

constexpr int kNumCabs = 11, kNumMics = 5;

inline const CabModel& cabModel (int i)
{
    static const Pk n { 1000, 1, 0 };
    static const CabModel c[kNumCabs] = {
        { "Guitar 1x12 Open Back",      90, 5200, { {120,1.2f,3}, {2400,1.0f,3}, {800,1,-2}, n, n } },
        { "Guitar 2x12 Combo",          85, 5400, { {110,1.2f,3.5f}, {1900,1.0f,4}, {4200,2,2}, n, n } },
        { "Guitar 4x12 Brit Closed",    80, 5000, { {110,1.0f,4}, {500,1.4f,2}, {2200,1.2f,5}, {3600,2,-2}, n } },
        { "Guitar 4x12 Modern",         70, 5600, { {90,1.0f,4}, {350,1.2f,-3}, {3000,1.0f,4}, {6500,2,2}, n } },
        { "Guitar 1x10 Tweed",         110, 4600, { {160,1.4f,3}, {2000,1.0f,4}, {900,1,-2}, n, n } },
        { "Bass 1x15 Vintage",          40, 3800, { {70,1.2f,4}, {250,1,2}, {800,1,-3}, {1800,1.5f,1}, n } },
        { "Bass 4x10 Ported",           45, 5200, { {95,1.1f,3}, {400,1.2f,-4}, {2500,1.2f,4}, n, n } },
        { "Bass 8x10 Fridge",           35, 4800, { {60,1.2f,4}, {120,1,2}, {500,1,-3}, {1500,1.2f,2}, n } },
        { "Bass 2x15 Ported",           35, 3800, { {55,1.2f,4}, {110,1,2}, {1000,1.2f,-3}, n, n } },
        { "Bass 2x10 Modern",           50, 6200, { {80,1,3}, {500,1,-4}, {2800,1.2f,5}, {5500,2,2}, n } },
        { "No cab (flat)",              20, 20000, { n, n, n, n, n } },
    };
    return c[std::clamp (i, 0, kNumCabs - 1)];
}

inline const MicModel& micModel (int i)
{
    static const Pk n { 1000, 1, 0 };
    static const MicModel m[kNumMics] = {
        { "Off (direct)",          20, 20000, { n, n, n } },
        { "Dynamic (57-style)",    80, 12000, { {5000,1.2f,4}, {300,1,-2}, n } },
        { "Dynamic (421-style)",   60, 13000, { {100,1,3}, {500,1,-3}, {3500,1,4} } },
        { "Ribbon (121-style)",    50,  7500, { {200,0.8f,3}, {4000,1.5f,-2}, n } },
        { "Condenser (87-style)",  40, 18000, { {150,1,1}, {9000,0.8f,4}, n } },
    };
    return m[std::clamp (i, 0, kNumMics - 1)];
}

class CabSim
{
public:
    void prepare (double sr) { fs = sr; reset(); valid = false; }
    void reset() { for (auto* b : all()) b->reset(); }

    /** pos: 0 = cone centre (bright) .. 1 = edge (dark). dist: 0 = close (proximity bass) .. 1 = far. */
    void update (int cab, int mic, float pos, float dist)
    {
        if (valid && cab == lc && mic == lm && pos == lp && dist == ld) return;
        valid = true; lc = cab; lm = mic; lp = pos; ld = dist;

        const CabModel& c = cabModel (cab);
        const MicModel& m = micModel (mic);
        hp.setHighPass (fs, c.hp, 0.7071);
        lp1.setLowPass (fs, c.lp, 0.7071); lp2.setLowPass (fs, c.lp, 0.7071);
        for (int i = 0; i < 5; ++i) pk[i].setPeak (fs, c.pk[i].f, c.pk[i].q, c.pk[i].g);

        micHP.setHighPass (fs, m.hp, 0.7071);
        micLP.setLowPass (fs, m.lp * (1.0f - 0.4f * dist), 0.7071);
        for (int i = 0; i < 3; ++i) micPk[i].setPeak (fs, m.pk[i].f, m.pk[i].q, m.pk[i].g);
        posShelf.setHighShelf (fs, 3000.0, 0.7, 4.0 - 9.0 * pos);
        proxShelf.setLowShelf (fs, 180.0, 0.7, (1.0 - dist) * 6.0);

        // normalise overall level so cab/mic changes don't jump in volume
        double sumDb = 0; const int N = 40;
        for (int i = 0; i < N; ++i)
        {
            const double f = 100.0 * std::pow (40.0, i / (double) (N - 1));   // 100 Hz .. 4 kHz
            double mag = 1.0;
            for (auto* b : all()) mag *= b->magnitude (f, fs);
            // all() lists hp three times; remove the duplicates
            mag /= std::pow (hp.magnitude (f, fs), 2.0);
            sumDb += 20.0 * std::log10 (std::max (mag, 1e-6));
        }
        norm = (float) std::pow (10.0, -(sumDb / N) / 20.0);
    }

    inline float process (float s) noexcept
    {
        s = hp.process (s);
        for (auto& b : pk) s = b.process (s);
        s = lp1.process (s); s = lp2.process (s);
        s = micHP.process (s);
        for (auto& b : micPk) s = b.process (s);
        s = posShelf.process (s); s = proxShelf.process (s);
        return micLP.process (s) * norm;
    }

private:
    std::array<Biquad*, 17> all() { return { &hp, &lp1, &lp2, &pk[0], &pk[1], &pk[2], &pk[3], &pk[4], &micHP, &micLP,
                                             &micPk[0], &micPk[1], &micPk[2], &posShelf, &proxShelf, &hp, &hp }; }
    double fs = 44100.0;
    Biquad hp, lp1, lp2, pk[5], micHP, micLP, micPk[3], posShelf, proxShelf;
    float norm = 1.0f;
    bool valid = false; int lc = -1, lm = -1; float lp = -1, ld = -1;
};
} // namespace tube
