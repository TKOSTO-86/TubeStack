#pragma once
#include "DspCommon.h"

namespace tube
{
constexpr int kNumFx = 20;

/** Base pedal. Parameters arrive normalised 0..1. Pre-amp slots use tick(); post-cab slots use tickStereo(). */
class Fx
{
public:
    virtual ~Fx() = default;
    virtual void prepare (double sr) { fs = sr; }
    virtual void reset() {}
    virtual void setParams (float a, float b, float c) = 0;
    virtual float tick (float x) = 0;
    virtual void tickStereo (float& l, float& r) { const float m = tick (0.5f * (l + r)); l = r = m; }
protected:
    double fs = 48000.0;
    /** helper for stereo-native effects */
    float monoFromStereo (float x) { float l = x, r = x; tickStereo (l, r); return 0.5f * (l + r); }
};

//==============================================================================
class GateFx : public Fx
{
public:
    void prepare (double sr) override { Fx::prepare (sr); env.set (sr, 1.0, 30.0); atk = 1.f - std::exp (-1.f / (0.002f * (float) sr)); reset(); }
    void reset() override { env.reset(); g = 1.f; open = true; }
    void setParams (float a, float b, float c) override
    {
        thr = dbToLin (-70.f + a * 50.f);
        rel = 1.f - std::exp (-1.f / ((20.f + b * 480.f) * 0.001f * (float) fs));
        floorG = dbToLin (-(10.f + c * 60.f));
    }
    float tick (float x) override
    {
        const float e = env.process (x);
        if (e > thr) open = true; else if (e < thr * 0.6f) open = false;
        const float t = open ? 1.f : floorG;
        g += (t > g ? atk : rel) * (t - g);
        return x * g;
    }
private:
    EnvFollower env; float thr = .01f, rel = .001f, atk = .01f, floorG = .1f, g = 1.f; bool open = true;
};

class CompressorFx : public Fx
{
public:
    void prepare (double sr) override { Fx::prepare (sr); reset(); }
    void reset() override { env.reset(); }
    void setParams (float a, float b, float c) override
    {
        thrDb = -6.f - a * 34.f;
        makeup = (-thrDb) * (1.f - 1.f / ratio) * 0.5f + (b - 0.5f) * 18.f;
        env.set (fs, 1.0 + c * 40.0, 150.0);
    }
    float tick (float x) override
    {
        const float e = env.process (x);
        const float over = 20.f * std::log10 (e + 1e-6f) - thrDb;
        const float gr = over > 0.f ? over * (1.f - 1.f / ratio) : 0.f;
        return x * dbToLin (makeup - gr);
    }
private:
    EnvFollower env; float thrDb = -20.f, makeup = 0.f; const float ratio = 4.f;
};

class BoostFx : public Fx
{
public:
    void reset() override { hs.reset(); }
    void setParams (float a, float b, float c) override
    {
        gain = dbToLin (a * 24.f); lvl = dbToLin (-12.f + c * 18.f);
        hs.setHighShelf (fs, 3000.0, 0.7, (b - 0.5) * 18.0);
    }
    float tick (float x) override { return fastTanh (hs.process (x * gain)) * lvl; }
private:
    Biquad hs; float gain = 1.f, lvl = 1.f;
};

class OverdriveFx : public Fx   // mid-hump overdrive: lows bypass the clipper
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 720.0, 0.5); pre.setCutoff (sr, 8000.0); reset(); }
    void reset() override { hp.reset(); pre.reset(); tone.reset(); }
    void setParams (float a, float b, float c) override
    {
        drive = dbToLin (6.f + a * 38.f); lvl = dbToLin (-6.f + c * 18.f);
        tone.setCutoff (fs, 500.0 * std::pow (12.0, (double) b));
    }
    float tick (float x) override
    {
        const float h = hp.process (pre.process (x));
        const float s = x * 0.7f + fastTanh (h * drive) * 0.8f;
        return tone.process (s) * lvl;
    }
private:
    Biquad hp; OnePoleLP pre, tone; float drive = 10.f, lvl = 1.f;
};

class DistortionFx : public Fx  // hard-clipping distortion
{
public:
    void prepare (double sr) override { Fx::prepare (sr); pre.setCutoff (sr, 7000.0); reset(); }
    void reset() override { pre.reset(); lp.reset(); }
    void setParams (float a, float b, float c) override
    {
        gain = dbToLin (10.f + a * 44.f); lvl = dbToLin (-20.f + c * 20.f);
        lp.setCutoff (fs, 20000.0 * std::pow (0.07, (double) b));
    }
    float tick (float x) override
    {
        float v = std::clamp (pre.process (x) * gain, -1.f, 1.f);
        v = 1.5f * v - 0.5f * v * v * v;          // cubic soft knee
        return lp.process (v * 0.5f) * lvl * 2.f;
    }
private:
    OnePoleLP pre, lp; float gain = 10.f, lvl = 1.f;
};

class FuzzFx : public Fx   // asymmetric germanium-style fuzz
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 60.0, 0.7071); dc.setCutoff (sr, 15.0); reset(); }
    void reset() override { hp.reset(); dc.reset(); lp.reset(); }
    void setParams (float a, float b, float c) override
    {
        gain = dbToLin (20.f + a * 40.f); lvl = dbToLin (-18.f + c * 18.f);
        lp.setCutoff (fs, 600.0 * std::pow (12.0, (double) b));
    }
    float tick (float x) override
    {
        const float s = hp.process (x) * gain + 0.15f;
        float y = s > 0.f ? fastTanh (s * 3.f) : fastTanh (s * 1.2f) * 0.7f;
        y = lp.process (dc.process (y));
        return y * lvl * 0.6f;
    }
private:
    Biquad hp; DCBlock dc; OnePoleLP lp; float gain = 50.f, lvl = 1.f;
};

class OctaverFx : public Fx   // analog-style mono octave down (flip-flop) + octave up (rectifier)
{
public:
    void prepare (double sr) override { Fx::prepare (sr); trk.setCutoff (sr, 350.0); subLP.setCutoff (sr, 180.0); env.set (sr, 3.0, 60.0); dcb.setCutoff (sr, 30.0); reset(); }
    void reset() override { trk.reset(); subLP.reset(); env.reset(); dcb.reset(); flip = false; pos = false; }
    void setParams (float a, float b, float c) override { subG = a * 1.2f; upG = b * 0.8f; dryG = c; }
    float tick (float x) override
    {
        const float t = trk.process (x), e = env.process (x), thr = std::max (0.005f, 0.08f * e);
        if (! pos && t > thr) { pos = true; flip = ! flip; } else if (pos && t < -thr) pos = false;
        const float sub = subLP.process ((flip ? 1.f : -1.f) * e);
        const float up = dcb.process (std::abs (t)) * 2.f;
        return x * dryG + sub * subG + up * upG;
    }
private:
    OnePoleLP trk, subLP; EnvFollower env; DCBlock dcb; bool flip = false, pos = false; float subG = .5f, upG = .2f, dryG = .5f;
};

class WahFx : public Fx
{
public:
    void reset() override { svf.reset(); posS = pos; }
    void setParams (float a, float b, float c) override { pos = a; q = 3.f + b * 6.f; mix = c; }
    float tick (float x) override
    {
        posS += 0.002f * (pos - posS);
        svf.set (fs, 400.0 * std::pow (5.5, (double) posS), q);
        float lp, bp, hp; svf.process (x, lp, bp, hp);
        return x * (1.f - mix) + bp * 2.5f * mix;
    }
private:
    SVF svf; float pos = .5f, posS = .5f, q = 5.f, mix = 1.f;
};

class EnvFilterFx : public Fx   // auto-wah (great on bass)
{
public:
    void prepare (double sr) override { Fx::prepare (sr); env.set (sr, 5.0, 80.0); reset(); }
    void reset() override { env.reset(); svf.reset(); }
    void setParams (float a, float b, float c) override { sens = a; base = 150.f + b * 500.f; q = 1.5f + c * 8.f; }
    float tick (float x) override
    {
        const float e = env.process (x), mod = std::min (1.f, e * (3.f + sens * 20.f));
        svf.set (fs, std::min (5000.0, (double) base * std::pow (2.0, (double) mod * 4.0)), q);
        float lp, bp, hp; svf.process (x, lp, bp, hp);
        return bp * 3.f + 0.3f * x;
    }
private:
    EnvFollower env; SVF svf; float sens = .5f, base = 300.f, q = 4.f;
};

class ChorusFx : public Fx
{
public:
    void prepare (double sr) override { Fx::prepare (sr); dl.init ((int) (sr * 0.05)); reset(); }
    void reset() override { dl.clear(); phase = 0; }
    void setParams (float a, float b, float c) override { rate = 0.1f + a * a * 5.9f; depth = 0.5f + b * 6.f; mix = c; }
    float tick (float x) override { return monoFromStereo (x); }
    void tickStereo (float& l, float& r) override
    {
        dl.push (0.5f * (l + r));
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float sr = (float) fs * 0.001f;
        const float wl = dl.read ((12.f + depth * std::sin (6.2831853f * phase)) * sr);
        const float wr = dl.read ((12.f + depth * std::sin (6.2831853f * (phase + 0.25f))) * sr);
        l += (wl - l) * mix; r += (wr - r) * mix;
    }
private:
    DelayLine dl; float phase = 0, rate = 1, depth = 3, mix = .5f;
};

class FlangerFx : public Fx
{
public:
    void prepare (double sr) override { Fx::prepare (sr); dl.init ((int) (sr * 0.02)); reset(); }
    void reset() override { dl.clear(); phase = 0; fbState = 0; }
    void setParams (float a, float b, float c) override { rate = 0.05f + a * a * 4.95f; depth = 0.5f + b * 4.5f; fb = c * 0.9f; }
    float tick (float x) override { return monoFromStereo (x); }
    void tickStereo (float& l, float& r) override
    {
        dl.push (fastTanh (0.5f * (l + r) + fb * fbState));
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float sr = (float) fs * 0.001f;
        const float wl = dl.read ((0.5f + depth * (0.5f + 0.5f * std::sin (6.2831853f * phase))) * sr);
        const float wr = dl.read ((0.5f + depth * (0.5f + 0.5f * std::sin (6.2831853f * (phase + 0.25f)))) * sr);
        fbState = wl;
        l = 0.5f * (l + wl); r = 0.5f * (r + wr);
    }
private:
    DelayLine dl; float phase = 0, rate = .5f, depth = 2, fb = .3f, fbState = 0;
};

class PhaserFx : public Fx
{
public:
    void reset() override { for (auto& s : z) s = 0; fbState = 0; phase = 0; }
    void setParams (float a, float b, float c) override { rate = 0.05f + a * a * 5.f; depth = b; fb = c * 0.85f; }
    float tick (float x) override
    {
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float lfo = 0.5f + 0.5f * std::sin (6.2831853f * phase);
        const float fc = 300.f * std::pow (2.f, depth * lfo * 4.5f);
        const float t = std::tan (3.14159265f * std::min (fc, (float) fs * 0.4f) / (float) fs);
        const float a = (t - 1.f) / (t + 1.f);
        float y = x + fb * fbState;
        for (auto& s : z) { const float o = a * y + s; s = y - a * o; y = o; }
        fbState = fastTanh (y);
        return 0.5f * (x + y);
    }
private:
    float z[4] = { 0, 0, 0, 0 }, fbState = 0, phase = 0, rate = .5f, depth = .5f, fb = .3f;
};

class TremoloFx : public Fx
{
public:
    void reset() override { phase = 0; }
    void setParams (float a, float b, float c) override { rate = 1.f + a * 11.f; depth = b; k = 1.f + c * 8.f; }
    float tick (float x) override
    {
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float shaped = fastTanh (std::sin (6.2831853f * phase) * k) / fastTanh (k);
        return x * (1.f - depth * 0.5f * (1.f - shaped));
    }
private:
    float phase = 0, rate = 5, depth = .5f, k = 1;
};

class DelayFx : public Fx
{
public:
    void prepare (double sr) override { Fx::prepare (sr); dl.init ((int) (sr * 1.1)); dr.init ((int) (sr * 1.1)); fl.setCutoff (sr, 5000.0); reset(); }
    void reset() override { dl.clear(); dr.clear(); fl.reset(); tS = tTarget; }
    void setParams (float a, float b, float c) override
    {
        tTarget = std::max (2.f, (float) (0.06 * std::pow (16.67, (double) a) * fs)); fb = b * 0.9f; mix = c;
        if (tS <= 0.f) tS = tTarget;
    }
    float tick (float x) override { return monoFromStereo (x); }
    void tickStereo (float& l, float& r) override     // ping-pong
    {
        tS += 0.0005f * (tTarget - tS);
        const float wl = dl.read (tS), wr = dr.read (tS), m = 0.5f * (l + r);
        dl.push (m + fl.process (wr) * fb);
        dr.push (wl);
        l += wl * mix; r += wr * mix;
    }
private:
    DelayLine dl, dr; OnePoleLP fl; float tS = 0, tTarget = 20000, fb = .4f, mix = .3f;
};

class ReverbFx : public Fx   // Freeverb-style stereo reverb
{
public:
    void prepare (double sr) override
    {
        Fx::prepare (sr);
        static const int combLen[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apLen[4]   = { 556, 441, 341, 225 };
        const double k = sr / 44100.0;
        for (int i = 0; i < 8; ++i) { combL[i].b.assign ((size_t) (combLen[i] * k), 0.f); combR[i].b.assign ((size_t) ((combLen[i] + 23) * k), 0.f); }
        for (int i = 0; i < 4; ++i) { apL[i].b.assign ((size_t) (apLen[i] * k), 0.f); apR[i].b.assign ((size_t) ((apLen[i] + 23) * k), 0.f); }
        reset();
    }
    void reset() override
    {
        for (auto& c : combL) c.clear();
        for (auto& c : combR) c.clear();
        for (auto& a : apL) a.clear();
        for (auto& a : apR) a.clear();
    }
    void setParams (float a, float b, float c) override { room = 0.7f + a * 0.28f; damp = b * 0.7f; mix = c; }
    float tick (float x) override { return monoFromStereo (x); }
    void tickStereo (float& l, float& r) override
    {
        const float in = 0.5f * (l + r) * 0.015f;
        float oL = 0.f, oR = 0.f;
        for (int i = 0; i < 8; ++i) { oL += combL[i].process (in, room, damp); oR += combR[i].process (in, room, damp); }
        for (int i = 0; i < 4; ++i) { oL = apL[i].process (oL); oR = apR[i].process (oR); }
        l += oL * mix * 3.f; r += oR * mix * 3.f;
    }
private:
    struct Comb
    {
        std::vector<float> b; size_t i = 0; float store = 0;
        void clear() { std::fill (b.begin(), b.end(), 0.f); store = 0; i = 0; }
        float process (float in, float fb, float damp) noexcept
        {
            const float out = b[i]; store = out * (1.f - damp) + store * damp;
            b[i] = in + store * fb; if (++i >= b.size()) i = 0; return out;
        }
    };
    struct AP
    {
        std::vector<float> b; size_t i = 0;
        void clear() { std::fill (b.begin(), b.end(), 0.f); i = 0; }
        float process (float in) noexcept
        {
            const float bo = b[i], out = -in + bo; b[i] = in + bo * 0.5f; if (++i >= b.size()) i = 0; return out;
        }
    };
    Comb combL[8], combR[8]; AP apL[4], apR[4]; float room = .84f, damp = .2f, mix = .3f;
};

class AcousticFx : public Fx   // electric/bass -> acoustic-ish piezo body simulation
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 70.0, 0.7071); lp.setLowPass (sr, 14000.0, 0.7071); reset(); }
    void reset() override { for (auto* f : { &hp, &lp, &b1, &b2, &b3, &t1, &t2 }) f->reset(); }
    void setParams (float a, float b, float c) override
    {
        b1.setPeak (fs, 105.0, 3.0, a * 8.0); b2.setPeak (fs, 215.0, 4.0, a * 5.0); b3.setPeak (fs, 700.0, 1.0, -3.0);
        t1.setPeak (fs, 4500.0, 1.0, b * 6.0); t2.setHighShelf (fs, 9000.0, 0.7, b * 6.0); mix = c;
    }
    float tick (float x) override
    {
        float s = fastTanh (hp.process (x) * 1.5f) / 1.5f;
        s = b1.process (s); s = b2.process (s); s = b3.process (s); s = t1.process (s); s = t2.process (s);
        return x + (lp.process (s) * 0.9f - x) * mix;
    }
private:
    Biquad hp, lp, b1, b2, b3, t1, t2; float mix = 1.f;
};

class KeysFx : public Fx   // monophonic pitch-tracking keyboard/synth voices
{
public:
    void prepare (double sr) override { Fx::prepare (sr); t1.setCutoff (sr, 900.0); t2.setCutoff (sr, 900.0); env.set (sr, 5.0, 80.0); slow.set (sr, 2.0, 400.0); reset(); }
    void reset() override
    {
        t1.reset(); t2.reset(); env.reset(); slow.reset(); svf.reset();
        freq = fSm = 0.f; since = 0; pos = false; hasPrev = false; mismatch = 0; ph = ph2 = phB = phC = 0.f; strAmp = 0.f;
    }
    void setParams (float a, float b, float c) override
    {
        voice = std::min (3, (int) (a * 4.f)); mix = c;
        svf.set (fs, 250.0 * std::pow (32.0, (double) b), 0.9);
    }
    float tick (float x) override
    {
        const float t = t2.process (t1.process (x)), e = env.process (x), pk = slow.process (x);
        const float h = std::max (0.01f, 0.25f * pk);
        ++since;
        if (! pos && t > h)
        {
            pos = true;
            if (hasPrev)
            {
                const float f = (float) fs / (float) since;
                if (f > 28.f && f < 1500.f)
                {
                    if (freq <= 0.f) freq = f;
                    else if (f / freq > 0.85f && f / freq < 1.18f) { freq += 0.35f * (f - freq); mismatch = 0; }
                    else if (++mismatch >= 3) { freq = f; mismatch = 0; }
                }
            }
            since = 0; hasPrev = true;
        }
        else if (pos && t < -h) pos = false;
        if ((double) since > fs * 0.05) { hasPrev = false; freq = 0.f; }

        fSm += 0.01f * (freq - fSm);
        const float amp = e > 0.008f ? e : 0.f;
        if (fSm < 20.f) return x * (1.f - mix);

        const float dt = fSm / (float) fs;
        auto adv = [] (float& p, float inc) { p += inc; if (p >= 1.f) p -= 1.f; };
        adv (ph, dt); adv (ph2, dt * 0.5f); adv (phB, dt * 1.007f); adv (phC, dt * 0.993f);
        const float tp = 6.2831853f;
        float s = 0.f; bool filt = true;
        switch (voice)
        {
            case 0: s = 0.45f * std::sin (tp * ph) + 0.3f * std::sin (2 * tp * ph) + 0.2f * std::sin (3 * tp * ph)
                      + 0.35f * std::sin (tp * ph2); filt = false; break;
            case 1: { const float a2 = std::min (1.f, e * 3.f);
                      s = 0.7f * std::sin (tp * ph + 2.2f * a2 * std::sin (tp * ph))
                        + 0.25f * std::sin (2 * tp * ph + a2 * std::sin (3 * tp * ph)); break; }
            case 2: s = saw (ph, dt); break;
            default: s = (saw (ph, dt) + saw (phB, dt * 1.007f) + saw (phC, dt * 0.993f)) * 0.4f;
                     strAmp += 0.0005f * (amp - strAmp); break;
        }
        float lp, bp, hp; svf.process (s, lp, bp, hp);
        s = filt ? lp : s;
        s *= (voice == 3 ? strAmp : amp) * 0.7f;
        return x * (1.f - mix) + s * mix;
    }
private:
    static float blep (float t, float dt) noexcept
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
        if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
        return 0.f;
    }
    static float saw (float p, float dt) noexcept { return 2.f * p - 1.f - blep (p, dt); }

    OnePoleLP t1, t2; EnvFollower env, slow; SVF svf;
    float freq = 0, fSm = 0, ph = 0, ph2 = 0, phB = 0, phC = 0, strAmp = 0, mix = .5f;
    int since = 0, mismatch = 0, voice = 0; bool pos = false, hasPrev = false;
};

class LoFiFx : public Fx
{
public:
    void reset() override { acc = 0; held = 0; }
    void setParams (float a, float b, float c) override { step = 2.f / std::pow (2.f, 16.f - a * 12.f); hold = 1.f + b * 31.f; mix = c; }
    float tick (float x) override
    {
        acc += 1.f; if (acc >= hold) { acc -= hold; held = std::round (x / step) * step; }
        return x + (held - x) * mix;
    }
private:
    float step = .001f, hold = 1.f, acc = 0, held = 0, mix = 1.f;
};

class EqFx : public Fx
{
public:
    void reset() override { lo.reset(); md.reset(); hi.reset(); }
    void setParams (float a, float b, float c) override
    {
        lo.setLowShelf (fs, 100.0, 0.7, (a - 0.5) * 24.0); md.setPeak (fs, 800.0, 0.7, (b - 0.5) * 24.0);
        hi.setHighShelf (fs, 4000.0, 0.7, (c - 0.5) * 24.0);
    }
    float tick (float x) override { return hi.process (md.process (lo.process (x))); }
private:
    Biquad lo, md, hi;
};

//==============================================================================
struct FxInfo { const char* name; const char* l1; const char* l2; const char* l3; };

inline const FxInfo& fxInfo (int type)
{
    static const FxInfo t[kNumFx] = {
        { "- Empty -",                    "", "", "" },
        { "Noise Gate",                   "Threshold", "Release", "Depth" },
        { "Compressor (opto-style)",      "Sustain", "Level", "Attack" },
        { "Clean Boost",                  "Gain", "Treble", "Level" },
        { "Overdrive (TS-style)",         "Drive", "Tone", "Level" },
        { "Distortion (RAT-style)",       "Distortion", "Filter", "Volume" },
        { "Fuzz (Face-style)",            "Fuzz", "Tone", "Level" },
        { "Octaver",                      "Sub", "Octave Up", "Dry" },
        { "Wah",                          "Pedal", "Q", "Mix" },
        { "Envelope Filter",              "Sens", "Freq", "Q" },
        { "Chorus",                       "Rate", "Depth", "Mix" },
        { "Flanger",                      "Rate", "Depth", "Feedback" },
        { "Phaser",                       "Rate", "Depth", "Feedback" },
        { "Tremolo",                      "Rate", "Depth", "Shape" },
        { "Delay (ping-pong)",            "Time", "Feedback", "Mix" },
        { "Reverb",                       "Size", "Damp", "Mix" },
        { "Acoustic Sim",                 "Body", "Sparkle", "Mix" },
        { "Keys Sim (pitch-tracking)",    "Voice", "Tone", "Mix" },
        { "Lo-Fi Crusher",                "Bits", "Rate", "Mix" },
        { "3-Band EQ",                    "Low", "Mid", "High" },
    };
    return t[std::clamp (type, 0, kNumFx - 1)];
}

inline std::unique_ptr<Fx> createFx (int type)
{
    switch (type)
    {
        case 1:  return std::make_unique<GateFx>();
        case 2:  return std::make_unique<CompressorFx>();
        case 3:  return std::make_unique<BoostFx>();
        case 4:  return std::make_unique<OverdriveFx>();
        case 5:  return std::make_unique<DistortionFx>();
        case 6:  return std::make_unique<FuzzFx>();
        case 7:  return std::make_unique<OctaverFx>();
        case 8:  return std::make_unique<WahFx>();
        case 9:  return std::make_unique<EnvFilterFx>();
        case 10: return std::make_unique<ChorusFx>();
        case 11: return std::make_unique<FlangerFx>();
        case 12: return std::make_unique<PhaserFx>();
        case 13: return std::make_unique<TremoloFx>();
        case 14: return std::make_unique<DelayFx>();
        case 15: return std::make_unique<ReverbFx>();
        case 16: return std::make_unique<AcousticFx>();
        case 17: return std::make_unique<KeysFx>();
        case 18: return std::make_unique<LoFiFx>();
        case 19: return std::make_unique<EqFx>();
        default: return nullptr;
    }
}
} // namespace tube
