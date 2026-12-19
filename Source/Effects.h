#pragma once
#include "DspCommon.h"

namespace tube
{
constexpr int kNumFx = 36;

/** Base pedal. Parameters arrive normalised 0..1. Pre-amp slots use tick(); post-cab slots use tickStereo(). */
class Fx
{
public:
    virtual ~Fx() = default;
    virtual void prepare (double sr) { fs = sr; }
    virtual void reset() {}
    virtual void setParams (float, float, float) {}
    /** all knobs, normalised 0..1 (up to 8). Default forwards the first three. */
    virtual void setAll (const float* p) { setParams (p[0], p[1], p[2]); }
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
protected:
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
protected:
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
protected:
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
//  Boss-style, DOD-style and bass-preamp pedals
//==============================================================================
class Ns2Fx : public GateFx   // noise suppressor: Threshold, Decay
{
public:
    void setAll (const float* p) override { GateFx::setParams (p[0], p[1], 0.6f); }
};

class Cs3Fx : public Fx   // compression sustainer: Level, Attack, Sustain, Tone
{
public:
    void reset() override { env.reset(); hs.reset(); }
    void setAll (const float* p) override
    {
        thrDb = -10.f - p[2] * 35.f; ratio = 3.f + p[2] * 9.f;
        env.set (fs, 1.0 + p[1] * 30.0, 200.0);
        makeup = (-thrDb) * (1.f - 1.f / ratio) * 0.5f + (p[0] - 0.5f) * 18.f;
        hs.setHighShelf (fs, 3000.0, 0.7, (p[3] - 0.5) * 12.0);
    }
    float tick (float x) override
    {
        const float e = env.process (x), over = 20.f * std::log10 (e + 1e-6f) - thrDb;
        const float gr = over > 0.f ? over * (1.f - 1.f / ratio) : 0.f;
        return hs.process (x * dbToLin (makeup - gr));
    }
private:
    EnvFollower env; Biquad hs; float thrDb = -20, ratio = 6, makeup = 0;
};

class Dod250Fx : public Fx   // classic DOD 250-style overdrive/preamp: Gain, Level
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 40.0, 0.7071); lp.setCutoff (sr, 6500.0); reset(); }
    void reset() override { hp.reset(); lp.reset(); }
    void setAll (const float* p) override { gain = dbToLin (6.f + p[0] * 34.f); lvl = dbToLin (-14.f + p[1] * 20.f); }
    float tick (float x) override
    {
        const float v = hp.process (x) * gain;
        const float y = v > 0.f ? fastTanh (v * 1.1f) : fastTanh (v * 0.9f);   // silicon-diode style, slightly asymmetric
        return lp.process (y * 0.7f) * lvl;
    }
private:
    Biquad hp; OnePoleLP lp; float gain = 10, lvl = 1;
};

class BassDiFx : public Fx   // SansAmp-style bass preamp: Level, Drive, Blend, Presence, Bass, Treble
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 30.0, 0.7071); dc.setCutoff (sr, 20.0); reset(); }
    void reset() override { hp.reset(); dc.reset(); bs.reset(); tr.reset(); pr.reset(); }
    void setAll (const float* p) override
    {
        lvl = dbToLin (-26.f + p[0] * 30.f); drive = dbToLin (p[1] * 32.f); blend = p[2];
        bs.setLowShelf (fs, 100.0, 0.7, (p[4] - 0.5) * 24.0); tr.setHighShelf (fs, 3500.0, 0.7, (p[5] - 0.5) * 24.0);
        pr.setHighShelf (fs, 6000.0, 0.7, p[3] * 9.0);
    }
    float tick (float x) override
    {
        float w = hp.process (x) * drive;
        w = dc.process (fastTanh (w + 0.06f) - fastTanh (0.06f)) * 0.7f;
        w = pr.process (tr.process (bs.process (w)));
        return (x * (1.f - blend) + w * blend) * lvl;
    }
private:
    Biquad hp, bs, tr, pr; DCBlock dc; float lvl = 1, drive = 4, blend = .5f;
};

class B7kFx : public Fx   // Darkglass B7K-style distortion: Level, Blend, Drive, Bass, Treble, Mids
{
public:
    void prepare (double sr) override { Fx::prepare (sr); hp.setHighPass (sr, 90.0, 0.7071); dryLP.setCutoff (sr, 260.0); pre.setCutoff (sr, 9000.0); reset(); }
    void reset() override { hp.reset(); dryLP.reset(); pre.reset(); bs.reset(); md.reset(); tr.reset(); }
    void setAll (const float* p) override
    {
        lvl = dbToLin (-26.f + p[0] * 28.f); blend = p[1]; drive = dbToLin (8.f + p[2] * 38.f);
        bs.setLowShelf (fs, 80.0, 0.7, (p[3] - 0.5) * 24.0); tr.setHighShelf (fs, 3500.0, 0.7, (p[4] - 0.5) * 24.0);
        md.setPeak (fs, 700.0, 0.8, (p[5] - 0.5) * 20.0);
    }
    float tick (float x) override
    {
        float w = pre.process (hp.process (x)) * drive;
        w = fastTanh (w * 1.5f) * 0.6f + std::clamp (w, -0.5f, 0.5f) * 0.4f;     // tight, hard-edged clip
        w = tr.process (md.process (bs.process (w)));
        const float low = dryLP.process (x);                                       // keep the low end clean
        return (low * (1.f - blend) + (x - low) * (1.f - blend) * 0.5f + w * blend * 0.9f) * lvl;
    }
private:
    Biquad hp, bs, md, tr; OnePoleLP dryLP, pre; float lvl = 1, blend = .5f, drive = 20;
};

class Sd1Fx : public OverdriveFx   // Level, Tone, Drive; asymmetric clipping
{
public:
    void setAll (const float* p) override { OverdriveFx::setParams (p[2], p[1], p[0]); }
    float tick (float x) override
    {
        const float h = hp.process (pre.process (x)), v = h * drive;
        const float c = v > 0.f ? fastTanh (v) : fastTanh (v * 0.7f) * 1.2f;
        return tone.process (x * 0.6f + c * 0.85f) * lvl;
    }
};

class Bd2Fx : public OverdriveFx   // Level, Tone, Gain; open, dynamic overdrive
{
public:
    void setAll (const float* p) override { OverdriveFx::setParams (p[2], p[1], p[0]); }
    float tick (float x) override
    {
        const float v = pre.process (x) * drive * 0.5f;
        const float c = fastTanh (v) * 0.7f + std::clamp (v, -0.8f, 0.8f) * 0.3f;
        return tone.process (x * 0.4f + c * 0.9f) * lvl;
    }
};

class Odb3Fx : public Fx   // Level, Low EQ, High EQ, Balance, Gain
{
public:
    void prepare (double sr) override { Fx::prepare (sr); pre.setCutoff (sr, 8000.0); reset(); }
    void reset() override { pre.reset(); lo.reset(); hi.reset(); }
    void setAll (const float* p) override
    {
        lvl = dbToLin (-24.f + p[0] * 24.f); bal = p[3]; gain = dbToLin (4.f + p[4] * 36.f);
        lo.setLowShelf (fs, 100.0, 0.7, (p[1] - 0.5) * 24.0); hi.setHighShelf (fs, 3000.0, 0.7, (p[2] - 0.5) * 24.0);
    }
    float tick (float x) override
    {
        float w = fastTanh (pre.process (x) * gain) * 0.7f;
        w = hi.process (lo.process (w));
        return (x * (1.f - bal) + w * bal * 1.1f) * lvl;
    }
private:
    OnePoleLP pre; Biquad lo, hi; float lvl = 1, bal = .5f, gain = 10;
};

class Ds1Fx : public DistortionFx   // Tone, Level, Dist
{
public:
    void prepare (double sr) override { DistortionFx::prepare (sr); split.setCutoff (sr, 1000.0); }
    void reset() override { DistortionFx::reset(); split.reset(); }
    void setAll (const float* p) override { DistortionFx::setParams (p[2], 0.0f, p[1]); tone = p[0]; }
    float tick (float x) override
    {
        float v = std::clamp (pre.process (x) * gain, -0.5f, 0.5f) * 2.f;
        const float low = split.process (v), high = v - low;
        return (low * (1.f - tone) + high * tone) * 1.3f * lvl;
    }
private:
    OnePoleLP split; float tone = .5f;
};

class MuffFx : public Fx   // Sustain, Tone, Volume
{
public:
    void prepare (double sr) override { Fx::prepare (sr); dc.setCutoff (sr, 20.0); lo.setCutoff (sr, 1200.0); pre.setCutoff (sr, 9000.0); reset(); }
    void reset() override { dc.reset(); lo.reset(); pre.reset(); }
    void setAll (const float* p) override { gain = dbToLin (10.f + p[0] * 36.f); tone = p[1]; lvl = dbToLin (-20.f + p[2] * 20.f); }
    float tick (float x) override
    {
        float s = fastTanh (pre.process (x) * gain);
        s = fastTanh (s * 4.f) * 0.8f;
        const float low = lo.process (s), high = s - low;
        return dc.process (low * (1.f - tone) * 1.4f + high * tone * 1.4f) * lvl;
    }
private:
    DCBlock dc; OnePoleLP lo, pre; float gain = 20, tone = .5f, lvl = .3f;
};

class Oc2Fx : public Fx   // Boss OC-2-style: Oct 2, Oct 1, Direct
{
public:
    void prepare (double sr) override { Fx::prepare (sr); trk.setCutoff (sr, 350.0); s1.setCutoff (sr, 200.0); s2.setCutoff (sr, 120.0); env.set (sr, 3.0, 60.0); reset(); }
    void reset() override { trk.reset(); s1.reset(); s2.reset(); env.reset(); f1 = f2 = pos = false; }
    void setAll (const float* p) override { g2 = p[0] * 1.3f; g1 = p[1] * 1.2f; gd = p[2]; }
    float tick (float x) override
    {
        const float t = trk.process (x), e = env.process (x), thr = std::max (0.005f, 0.08f * e);
        if (! pos && t > thr) { pos = true; f1 = ! f1; if (f1) f2 = ! f2; } else if (pos && t < -thr) pos = false;
        return x * gd + s1.process ((f1 ? 1.f : -1.f) * e) * g1 + s2.process ((f2 ? 1.f : -1.f) * e) * g2;
    }
private:
    OnePoleLP trk, s1, s2; EnvFollower env; bool f1 = false, f2 = false, pos = false; float g1 = .5f, g2 = .3f, gd = .5f;
};

class MuTronFx : public Fx   // envelope filter: Sens, Range, Peak, Mode (LP / BP / HP)
{
public:
    void prepare (double sr) override { Fx::prepare (sr); env.set (sr, 5.0, 90.0); reset(); }
    void reset() override { env.reset(); svf.reset(); }
    void setAll (const float* p) override { sens = p[0]; base = 120.f + p[1] * 500.f; q = 1.5f + p[2] * 9.f; mode = p[3]; }
    float tick (float x) override
    {
        const float e = env.process (x), mod = std::min (1.f, e * (3.f + sens * 22.f));
        svf.set (fs, std::min (5000.0, (double) base * std::pow (2.0, (double) mod * 4.0)), q);
        float lp, bp, hp; svf.process (x, lp, bp, hp);
        const float y = mode < 0.33f ? lp * 1.4f : mode < 0.66f ? bp * 2.5f : hp * 1.4f;
        return y + 0.15f * x;
    }
private:
    EnvFollower env; SVF svf; float sens = .5f, base = 300.f, q = 4.f, mode = .5f;
};

class Ce2Fx : public ChorusFx   // Rate, Depth  (dry + wet, classic mono-style chorus)
{
public:
    void setAll (const float* p) override { rate = 0.2f + p[0] * p[0] * 4.f; depth = 0.4f + p[1] * 3.0f; mix = 0.5f; }
};

class Ch1Fx : public ChorusFx   // E.Level, EQ, Rate, Depth
{
public:
    void prepare (double sr) override { ChorusFx::prepare (sr); }
    void reset() override { ChorusFx::reset(); fl.reset(); fr.reset(); }
    void setAll (const float* p) override
    {
        rate = 0.1f + p[2] * p[2] * 5.f; depth = 0.5f + p[3] * 5.f; mix = p[0];
        fl.setHighShelf (fs, 2000.0, 0.7, (p[1] - 0.5) * 18.0); fr.setHighShelf (fs, 2000.0, 0.7, (p[1] - 0.5) * 18.0);
    }
    void tickStereo (float& l, float& r) override
    {
        dl.push (0.5f * (l + r));
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float sr = (float) fs * 0.001f;
        const float wl = fl.process (dl.read ((12.f + depth * std::sin (6.2831853f * phase)) * sr));
        const float wr = fr.process (dl.read ((12.f + depth * std::sin (6.2831853f * (phase + 0.25f))) * sr));
        l += wl * mix; r += wr * mix;
    }
private:
    Biquad fl, fr;
};

class Ph3Fx : public Fx   // Rate, Depth, Resonance, Mode (4 / 8 / 12 stages)
{
public:
    void reset() override { for (auto& s : z) s = 0; fbState = 0; phase = 0; }
    void setAll (const float* p) override
    {
        rate = 0.05f + p[0] * p[0] * 6.f; depth = p[1]; fb = p[2] * 0.9f; stages = p[3] < 0.33f ? 4 : p[3] < 0.66f ? 8 : 12;
    }
    float tick (float x) override
    {
        phase += rate / (float) fs; if (phase >= 1.f) phase -= 1.f;
        const float lfo = 0.5f + 0.5f * std::sin (6.2831853f * phase);
        const float fc = 250.f * std::pow (2.f, depth * lfo * 5.f);
        const float t = std::tan (3.14159265f * std::min (fc, (float) fs * 0.4f) / (float) fs), a = (t - 1.f) / (t + 1.f);
        float y = x + fb * fbState;
        for (int i = 0; i < stages; ++i) { const float o = a * y + z[i]; z[i] = y - a * o; y = o; }
        fbState = fastTanh (y);
        return 0.5f * (x + y);
    }
private:
    float z[12] = {}, fbState = 0, phase = 0, rate = .5f, depth = .5f, fb = .3f; int stages = 4;
};

class Dd3Fx : public DelayFx   // E.Level, F.Back, D.Time
{
public:
    void setAll (const float* p) override { DelayFx::setParams (p[2], p[1], p[0]); }
};

class Geb7Fx : public Fx   // 7-band bass EQ + level (50, 120, 400, 500, 800, 4.5k, 10k Hz)
{
public:
    void reset() override { for (auto& b : bands) b.reset(); }
    void setAll (const float* p) override
    {
        static const double f[7] = { 50, 120, 400, 500, 800, 4500, 10000 };
        for (int i = 0; i < 7; ++i) bands[i].setPeak (fs, f[i], 1.4, (p[i] - 0.5) * 30.0);
        lvl = dbToLin ((p[7] - 0.5f) * 24.f);
    }
    float tick (float x) override { for (auto& b : bands) x = b.process (x); return x * lvl; }
private:
    Biquad bands[7]; float lvl = 1;
};

//==============================================================================
constexpr int kMaxKnobs = 8;

struct FxInfo
{
    const char* name;
    uint32_t color;       // pedal body colour in the UI
    int knobs;
    const char* labels[kMaxKnobs];
};

inline const FxInfo& fxInfo (int type)
{
    static const FxInfo t[kNumFx] = {
        { "- Empty -",                          0xff3a3a3a, 0, {} },
        { "Noise Gate",                         0xff4a4f55, 3, { "Threshold", "Release", "Depth" } },
        { "Boss NS-2-style Noise Suppressor",   0xff8a8f95, 2, { "Threshold", "Decay" } },
        { "Compressor (opto-style)",            0xff2f6f8f, 3, { "Sustain", "Level", "Attack" } },
        { "Boss CS-3-style Comp Sustainer",     0xff2f9d96, 4, { "Level", "Attack", "Sustain", "Tone" } },
        { "Clean Boost",                        0xffb0b4b8, 3, { "Gain", "Treble", "Level" } },
        { "DOD 250-style Overdrive/Preamp",     0xffe0cf3a, 2, { "Gain", "Level" } },
        { "SansAmp-style Bass Preamp DI",       0xff1d1d1f, 6, { "Level", "Drive", "Blend", "Presence", "Bass", "Treble" } },
        { "Darkglass B7K-style Distortion",     0xff3a2a55, 6, { "Level", "Blend", "Drive", "Bass", "Treble", "Mids" } },
        { "Overdrive (TS-style)",               0xff3f9b4a, 3, { "Drive", "Tone", "Level" } },
        { "Boss SD-1-style Super Overdrive",    0xffe3bf25, 3, { "Level", "Tone", "Drive" } },
        { "Boss BD-2-style Blues Driver",       0xff3a78cf, 3, { "Level", "Tone", "Gain" } },
        { "Boss ODB-3-style Bass Overdrive",    0xffb58a2b, 5, { "Level", "Low EQ", "High EQ", "Balance", "Gain" } },
        { "Distortion (RAT-style)",             0xff202020, 3, { "Distortion", "Filter", "Volume" } },
        { "Boss DS-1-style Distortion",         0xffe46a1c, 3, { "Tone", "Level", "Dist" } },
        { "Fuzz (Face-style)",                  0xffa52a2a, 3, { "Fuzz", "Tone", "Level" } },
        { "Fuzz (Muff-style)",                  0xff2c2c30, 3, { "Sustain", "Tone", "Volume" } },
        { "Octaver (Sub / Up)",                 0xff6a4fa0, 3, { "Sub", "Octave Up", "Dry" } },
        { "Boss OC-2-style Octave",             0xffcf4d2a, 3, { "Oct 2", "Oct 1", "Direct" } },
        { "Wah",                                0xff6d7077, 3, { "Pedal", "Q", "Mix" } },
        { "Envelope Filter (Mu-Tron-style)",    0xffb7791f, 4, { "Sens", "Range", "Peak", "Mode" } },
        { "Chorus",                             0xff4f93c9, 3, { "Rate", "Depth", "Mix" } },
        { "Boss CE-2-style Chorus",             0xff7fb4e3, 2, { "Rate", "Depth" } },
        { "Boss CH-1-style Super Chorus",       0xff63a3d6, 4, { "E.Level", "EQ", "Rate", "Depth" } },
        { "Flanger",                            0xff8a5aa8, 3, { "Rate", "Depth", "Feedback" } },
        { "Phaser",                             0xffd48a2a, 3, { "Rate", "Depth", "Feedback" } },
        { "Boss PH-3-style Phase Shifter",      0xffd36fa8, 4, { "Rate", "Depth", "Resonance", "Mode" } },
        { "Tremolo",                            0xff3d8a73, 3, { "Rate", "Depth", "Shape" } },
        { "Delay (ping-pong)",                  0xff2f5fa8, 3, { "Time", "Feedback", "Mix" } },
        { "Boss DD-3-style Digital Delay",      0xffe4e4e4, 3, { "E.Level", "F.Back", "D.Time" } },
        { "Reverb",                             0xff3c8f87, 3, { "Size", "Damp", "Mix" } },
        { "Acoustic Sim",                       0xff9a6b3a, 3, { "Body", "Sparkle", "Mix" } },
        { "Keys Sim (pitch-tracking)",          0xff7a3f9a, 3, { "Voice", "Tone", "Mix" } },
        { "Lo-Fi Crusher",                      0xff5a5f2a, 3, { "Bits", "Rate", "Mix" } },
        { "3-Band EQ",                          0xff6b6f73, 3, { "Low", "Mid", "High" } },
        { "Boss GEB-7-style 7-Band Bass EQ",    0xff8f9296, 8, { "50", "120", "400", "500", "800", "4.5k", "10k", "Level" } },
    };
    return t[std::clamp (type, 0, kNumFx - 1)];
}

inline std::unique_ptr<Fx> createFx (int type)
{
    switch (type)
    {
        case 1:  return std::make_unique<GateFx>();
        case 2:  return std::make_unique<Ns2Fx>();
        case 3:  return std::make_unique<CompressorFx>();
        case 4:  return std::make_unique<Cs3Fx>();
        case 5:  return std::make_unique<BoostFx>();
        case 6:  return std::make_unique<Dod250Fx>();
        case 7:  return std::make_unique<BassDiFx>();
        case 8:  return std::make_unique<B7kFx>();
        case 9:  return std::make_unique<OverdriveFx>();
        case 10: return std::make_unique<Sd1Fx>();
        case 11: return std::make_unique<Bd2Fx>();
        case 12: return std::make_unique<Odb3Fx>();
        case 13: return std::make_unique<DistortionFx>();
        case 14: return std::make_unique<Ds1Fx>();
        case 15: return std::make_unique<FuzzFx>();
        case 16: return std::make_unique<MuffFx>();
        case 17: return std::make_unique<OctaverFx>();
        case 18: return std::make_unique<Oc2Fx>();
        case 19: return std::make_unique<WahFx>();
        case 20: return std::make_unique<MuTronFx>();
        case 21: return std::make_unique<ChorusFx>();
        case 22: return std::make_unique<Ce2Fx>();
        case 23: return std::make_unique<Ch1Fx>();
        case 24: return std::make_unique<FlangerFx>();
        case 25: return std::make_unique<PhaserFx>();
        case 26: return std::make_unique<Ph3Fx>();
        case 27: return std::make_unique<TremoloFx>();
        case 28: return std::make_unique<DelayFx>();
        case 29: return std::make_unique<Dd3Fx>();
        case 30: return std::make_unique<ReverbFx>();
        case 31: return std::make_unique<AcousticFx>();
        case 32: return std::make_unique<KeysFx>();
        case 33: return std::make_unique<LoFiFx>();
        case 34: return std::make_unique<EqFx>();
        case 35: return std::make_unique<Geb7Fx>();
        default: return nullptr;
    }
}
} // namespace tube
