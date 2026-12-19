#pragma once
#include "DspCommon.h"

namespace tube
{
/** Ambience / room microphone: pre-delay + early reflections + small diffuse tail. Mono in, stereo wet out. */
class RoomMic
{
public:
    static constexpr int kNumRooms = 3;   // 0 booth, 1 studio, 2 hall
    static const char* roomName (int i) { static const char* n[] = { "Booth", "Studio", "Hall" }; return n[std::clamp (i, 0, 2)]; }

    void prepare (double sr)
    {
        fs = sr;
        pre.init ((int) (sr * 0.06)); er.init ((int) (sr * 0.12));
        static const int combLen[6] = { 1116, 1188, 1277, 1356, 1422, 1491 };
        static const int apLen[2]   = { 556, 441 };
        const double k = sr / 44100.0;
        for (int i = 0; i < 6; ++i) { cL[i].b.assign ((size_t) (combLen[i] * k), 0.f); cR[i].b.assign ((size_t) ((combLen[i] + 23) * k), 0.f); }
        for (int i = 0; i < 2; ++i) { aL[i].b.assign ((size_t) (apLen[i] * k), 0.f); aR[i].b.assign ((size_t) ((apLen[i] + 23) * k), 0.f); }
        reset();
    }
    void reset()
    {
        pre.clear(); er.clear(); lpL.reset(); lpR.reset(); hp.reset();
        for (auto& c : cL) c.clear();
        for (auto& c : cR) c.clear();
        for (auto& a : aL) a.clear();
        for (auto& a : aR) a.clear();
    }
    /** type 0..2, distance 0..1, tone 0..1 (dark..bright) */
    void set (int type, float distance, float tone)
    {
        static const float roomFb[3] = { 0.62f, 0.76f, 0.88f }, damp[3] = { 0.55f, 0.45f, 0.30f }, scale[3] = { 0.6f, 1.0f, 1.8f };
        t = std::clamp (type, 0, 2);
        fb = roomFb[t]; dmp = damp[t]; sc = scale[t];
        preSamples = (float) (fs * (0.002 + 0.03 * distance));
        lpL.setCutoff (fs, 1500.0 * std::pow (8.0, (double) tone)); lpR.setCutoff (fs, 1500.0 * std::pow (8.0, (double) tone));
        hp.setHighPass (fs, 120.0, 0.7071);
        wetGain = 1.0f / (1.0f + 1.2f * distance) * 1.1f;
    }
    inline void process (float x, float& wl, float& wr) noexcept
    {
        pre.push (hp.process (x));
        const float d = pre.read (std::max (1.0f, preSamples));
        er.push (d);
        static const float tapsL[5] = { 0.0043f, 0.0097f, 0.0161f, 0.0233f, 0.0311f }, tapsR[5] = { 0.0061f, 0.0121f, 0.0189f, 0.0267f, 0.0352f };
        static const float gains[5] = { 0.7f, 0.55f, 0.42f, 0.3f, 0.22f };
        float eL = 0, eR = 0;
        for (int i = 0; i < 5; ++i)
        {
            eL += er.read (tapsL[i] * sc * (float) fs) * gains[i];
            eR += er.read (tapsR[i] * sc * (float) fs) * gains[i];
        }
        const float in = d * 0.02f;
        float oL = 0, oR = 0;
        for (int i = 0; i < 6; ++i) { oL += cL[i].process (in, fb, dmp); oR += cR[i].process (in, fb, dmp); }
        for (int i = 0; i < 2; ++i) { oL = aL[i].process (oL); oR = aR[i].process (oR); }
        wl = lpL.process (eL * 0.5f + oL * 3.0f) * wetGain;
        wr = lpR.process (eR * 0.5f + oR * 3.0f) * wetGain;
    }
private:
    struct Comb
    {
        std::vector<float> b; size_t i = 0; float store = 0;
        void clear() { std::fill (b.begin(), b.end(), 0.f); store = 0; i = 0; }
        float process (float in, float f, float damp) noexcept
        { const float o = b[i]; store = o * (1.f - damp) + store * damp; b[i] = in + store * f; if (++i >= b.size()) i = 0; return o; }
    };
    struct AP
    {
        std::vector<float> b; size_t i = 0;
        void clear() { std::fill (b.begin(), b.end(), 0.f); i = 0; }
        float process (float in) noexcept { const float bo = b[i], o = -in + bo; b[i] = in + bo * 0.5f; if (++i >= b.size()) i = 0; return o; }
    };
    double fs = 44100.0; int t = 1;
    DelayLine pre, er; OnePoleLP lpL, lpR; Biquad hp;
    Comb cL[6], cR[6]; AP aL[2], aR[2];
    float fb = .76f, dmp = .45f, sc = 1.f, preSamples = 10.f, wetGain = 1.f;
};
} // namespace tube
