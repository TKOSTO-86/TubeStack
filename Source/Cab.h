#pragma once
#include "DspCommon.h"

namespace tube
{
/** Procedural bass cabinet + microphone model (parametric curves, no impulse responses). */
struct Pk { float f, q, g; };
struct CabModel { const char* name; float hp, lp; bool tweeter; Pk pk[5]; };
struct MicModel { const char* name; float hp, lp; Pk pk[3]; };

constexpr int kNumCabs = 14, kNumMics = 8;

inline const CabModel& cabModel (int i)
{
    static const Pk n { 1000, 1, 0 };
    static const CabModel c[kNumCabs] = {
        { "Mesa Powerhouse-style 4x10",   45,  6000, false, { {90,1.1f,3},   {350,1.0f,-3.5f}, {1800,1,2},     {3200,1.5f,3},  n } },
        { "Mesa Subway-style 2x10",       50,  6500, false, { {100,1,2.5f},  {450,1,-3},       {2200,1.2f,3.5f},{5000,2,1.5f},  n } },
        { "Mesa Subway-style 1x15",       40,  4500, false, { {70,1.2f,3.5f},{250,1,1},        {900,1,-2.5f},  {2000,1.2f,1.5f}, n } },
        { "Hartke HyDrive-style 4x10",    42,  8500, false, { {85,1.1f,2.5f},{300,1,-2},       {2500,1,4},     {4500,1.5f,3.5f}, {7000,3,1.5f} } },
        { "Hartke HyDrive-style 2x10",    50,  8500, false, { {95,1,2},      {400,1,-2.5f},    {2800,1,4},     {5000,1.5f,3},  n } },
        { "Hartke HyDrive-style 8x10",    35,  7500, false, { {60,1.2f,3.5f},{150,1,1.5f},     {500,1,-3},     {2500,1.2f,3.5f},{4500,1.5f,2} } },
        { "Genz Benz NeoX-style 2x10T",   50, 10000, true,  { {100,1,2},     {450,1,-2},       {2800,1.2f,2.5f},{6500,1.5f,2}, n } },
        { "Genz Benz NeoX-style 4x10T",   42, 11000, true,  { {85,1,2.5f},   {350,1,-2.5f},    {2500,1.2f,2.5f},{7000,1.5f,2}, n } },
        { "Genz Benz NeoX-style 1x12T",   48, 10000, true,  { {95,1.2f,3},   {400,1,-1.5f},    {2200,1,2},     {6500,2,2},     n } },
        { "Classic 1x15 sealed",          38,  3800, false, { {65,1.3f,4},   {220,1,1.5f},     {800,1,-3},     {1800,1.5f,1},  n } },
        { "Classic 4x10 ported",          45,  5200, false, { {95,1.1f,3},   {400,1.2f,-4},    {2500,1.2f,4},  n, n } },
        { "Classic 8x10 fridge",          35,  4800, false, { {60,1.2f,4},   {120,1,2},        {500,1,-3},     {1500,1.2f,2},  n } },
        { "Classic 2x15 ported",          35,  3800, false, { {55,1.2f,4},   {110,1,2},        {1000,1.2f,-3}, n, n } },
        { "No cab (flat)",                20, 20000, false, { n, n, n, n, n } },
    };
    return c[std::clamp (i, 0, kNumCabs - 1)];
}

inline const MicModel& micModel (int i)
{
    static const Pk n { 1000, 1, 0 };
    static const MicModel m[kNumMics] = {
        { "Off (direct)",               20, 20000, { n, n, n } },
        { "Dynamic (SM57-style)",       80, 12000, { {5000,1.2f,4}, {300,1,-2}, n } },
        { "Dynamic (MD421-style)",      60, 13000, { {100,1,3}, {500,1,-3}, {3500,1,4} } },
        { "Dynamic (RE20-style)",       45, 14000, { {120,1,1}, {350,1,-1.5f}, {3500,1.2f,2} } },
        { "Kick mic (D112-style)",      30, 11000, { {70,0.9f,4}, {400,1.2f,-5}, {3500,1,3.5f} } },
        { "Ribbon (R121-style)",        50,  8000, { {200,0.8f,3}, {4000,1.5f,-2}, n } },
        { "Condenser (U87-style)",      40, 18000, { {150,1,1}, {9000,0.8f,4}, n } },
        { "Condenser (C414-style)",     35, 18000, { {100,1,0.5f}, {5000,1,2.5f}, {12000,1,3} } },
    };
    return m[std::clamp (i, 0, kNumMics - 1)];
}

class CabSim
{
public:
    void prepare (double sr) { fs = sr; reset(); valid = false; }
    void reset() { for (auto* b : all()) b->reset(); }

    /** pos: 0 = cone centre (bright) .. 1 = edge (dark). dist: 0 = close (proximity bass) .. 1 = far.
        tweeter: 0..1, only audible on cabs with a tweeter. */
    void update (int cab, int mic, float pos, float dist, float tweeter)
    {
        if (valid && cab == lc && mic == lm && pos == lpos && dist == ldist && tweeter == ltw) return;
        valid = true; lc = cab; lm = mic; lpos = pos; ldist = dist; ltw = tweeter;

        const CabModel& c = cabModel (cab);
        const MicModel& m = micModel (mic);
        hp.setHighPass (fs, c.hp, 0.7071);
        lp1.setLowPass (fs, c.lp, 0.7071); lp2.setLowPass (fs, c.lp, 0.7071);
        for (int i = 0; i < 5; ++i) pk[i].setPeak (fs, c.pk[i].f, c.pk[i].q, c.pk[i].g);
        tw.setHighShelf (fs, 6000.0, 0.7, c.tweeter ? (tweeter - 0.5) * 12.0 : 0.0);

        micHP.setHighPass (fs, m.hp, 0.7071);
        micLP.setLowPass (fs, m.lp * (1.0f - 0.4f * dist), 0.7071);
        for (int i = 0; i < 3; ++i) micPk[i].setPeak (fs, m.pk[i].f, m.pk[i].q, m.pk[i].g);
        posShelf.setHighShelf (fs, 3000.0, 0.7, mic == 0 ? 0.0 : 4.0 - 9.0 * pos);
        proxShelf.setLowShelf (fs, 180.0, 0.7, mic == 0 ? 0.0 : (1.0 - dist) * 6.0);

        // keep overall level consistent when switching cab / mic
        double sumDb = 0; const int N = 40;
        for (int i = 0; i < N; ++i)
        {
            const double f = 100.0 * std::pow (40.0, i / (double) (N - 1));
            double mag = 1.0;
            for (auto* b : all()) mag *= b->magnitude (f, fs);
            sumDb += 20.0 * std::log10 (std::max (mag, 1e-6));
        }
        norm = (float) std::pow (10.0, -(sumDb / N) / 20.0);
    }

    inline float process (float s) noexcept
    {
        s = hp.process (s);
        for (auto& b : pk) s = b.process (s);
        s = tw.process (s);
        s = lp1.process (s); s = lp2.process (s);
        s = micHP.process (s);
        for (auto& b : micPk) s = b.process (s);
        s = posShelf.process (s); s = proxShelf.process (s);
        return micLP.process (s) * norm;
    }

private:
    std::array<Biquad*, 16> all()
    {
        return { &hp, &lp1, &lp2, &pk[0], &pk[1], &pk[2], &pk[3], &pk[4], &tw, &micHP, &micLP,
                 &micPk[0], &micPk[1], &micPk[2], &posShelf, &proxShelf };
    }
    double fs = 44100.0;
    Biquad hp, lp1, lp2, pk[5], tw, micHP, micLP, micPk[3], posShelf, proxShelf;
    float norm = 1.0f;
    bool valid = false; int lc = -1, lm = -1; float lpos = -1, ldist = -1, ltw = -1;
};
} // namespace tube
