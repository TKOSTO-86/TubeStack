#pragma once
#include "DspCommon.h"
#include "Models.h"
#include <cstring>

namespace tube
{
/** Bass amp head. Signal path (per model):
      input pad/mute -> HPF -> bright -> [4x OS: tube / solid-state preamp stages] -> tone stack, shape filters,
      graphic or semi-parametric EQ, compressor, volume -> (DI tap) -> [4x OS: master + power stage / limiter]. */
class Amp
{
public:
    struct Params
    {
        float k[10] = { 5, 5, 5, 5, 5, 5, 5, 5, 5, 5 };
        float f[5]  = { 3, 3, 3, 3, 3 };
        float s[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        float w[6]  = { 0, 0, 0, 0, 0, 0 };
        float sel = 0, model = 0, inputDb = 0;
        bool operator== (const Params& o) const noexcept { return std::memcmp (this, &o, sizeof (Params)) == 0; }
    };

    void prepare (double sampleRate, int maxBlockSize)
    {
        fs = sampleRate; osFs = fs * 4.0;
        os1.initProcessing ((size_t) std::max (1, maxBlockSize));
        os2.initProcessing ((size_t) std::max (1, maxBlockSize));
        inGain.reset (fs, 0.03); volSm.reset (fs, 0.03);
        g1Sm.reset (osFs, 0.03); g2Sm.reset (osFs, 0.03); g3Sm.reset (osFs, 0.03); lvlASm.reset (osFs, 0.03); lvlBSm.reset (osFs, 0.03);
        masterSm.reset (osFs, 0.03);
        c1.setCutoff (osFs, 25.0); c2.setCutoff (osFs, 20.0); c3.setCutoff (osFs, 20.0); outDC.setCutoff (osFs, 15.0);
        compAtk = 1.f - (float) std::exp (-1.0 / (0.012 * fs)); compRel = 1.f - (float) std::exp (-1.0 / (0.160 * fs));
        firstBlock = true; haveParams = false;
        reset();
    }

    void reset()
    {
        os1.reset(); os2.reset();
        for (auto* b : { &inHP, &brightF, &bassF, &midF, &trebF, &sh0, &sh1, &sh2 }) b->reset();
        for (auto& b : eq) b.reset();
        c1.reset(); c2.reset(); c3.reset(); outDC.reset();
        compEnv = 0;
    }

    int getLatencySamples() const { return (int) std::lround (os1.getLatencyInSamples() + os2.getLatencyInSamples()); }
    int getPostEqLatencySamples() const { return (int) std::lround (os2.getLatencyInSamples()); }

    /** Processes in place. diPost (optional) receives the post-EQ / pre-power-amp signal. */
    void process (float* x, int n, const Params& p, float* diPost)
    {
        const int model = std::clamp ((int) p.model, 0, kNumAmps - 1);
        const Voice& v = voice (model);
        if (! haveParams || ! (p == lastParams)) { updateFilters (p, v); lastParams = p; haveParams = true; }

        auto K = [&] (int i) { return p.k[i] * 0.1f; };
        const bool activeIn = p.w[0] > 0.5f, mute = v.hasMute && p.w[5] > 0.5f;
        const bool hiGain = v.hasHiGain && p.w[4] > 0.5f;

        const float tIn = mute ? 0.0f : dbToLin (p.inputDb + (activeIn ? -10.0f : 0.0f));
        const float gk = v.gainKnob >= 0 ? K (v.gainKnob) : 0.5f;
        float tG1 = dbToLin (v.g1Min + gk * (v.g1Max - v.g1Min) + (hiGain ? v.hiGainDb : 0.0f));
        const float tG2 = dbToLin (v.g2Db), tG3 = dbToLin (v.g3Db);
        const float tVol = v.volKnob >= 0 ? taper (K (v.volKnob)) : 1.0f;
        const float tMaster = (v.masterKnob >= 0 ? taper (K (v.masterKnob)) : 1.0f) * dbToLin (v.powerDb);
        const float levelA = hybrid (v) ? taper (K (0)) * 1.4f : 1.0f, levelB = hybrid (v) ? taper (K (1)) * 1.1f : 0.0f;
        if (hybrid (v)) tG1 = dbToLin (6.0f);

        if (firstBlock)
        {
            inGain.setCurrentAndTargetValue (tIn); volSm.setCurrentAndTargetValue (tVol);
            g1Sm.setCurrentAndTargetValue (tG1); g2Sm.setCurrentAndTargetValue (tG2); g3Sm.setCurrentAndTargetValue (tG3);
            lvlASm.setCurrentAndTargetValue (levelA); lvlBSm.setCurrentAndTargetValue (levelB);
            masterSm.setCurrentAndTargetValue (tMaster);
            firstBlock = false;
        }
        inGain.setTargetValue (tIn); volSm.setTargetValue (tVol * dbToLin (v.trimDb + soloDb (p, model)));
        g1Sm.setTargetValue (tG1); g2Sm.setTargetValue (tG2); g3Sm.setTargetValue (tG3);
        lvlASm.setTargetValue (levelA); lvlBSm.setTargetValue (levelB); masterSm.setTargetValue (tMaster);

        cur = &v; limiter = (model == 3 && p.w[4] > 0.5f);
        compOn = compEnabled (p, model);
        compThr = -K (7) * 40.0f;
        compRatio = (model == 4) ? 2.0f + K (7) * 10.0f : 1.5f * std::pow (13.0f, K (8));
        compMakeup = dbToLin (-compThr * (1.0f - 1.0f / compRatio) * 0.45f);

        // --- base rate: input stage
        for (int i = 0; i < n; ++i) x[i] = brightF.process (inHP.process (x[i] * inGain.getNextValue()));

        // --- 4x oversampled preamp nonlinearity
        {
            float* ch[1] = { x };
            juce::dsp::AudioBlock<float> block (ch, 1, (size_t) n);
            auto up = os1.processSamplesUp (block);
            float* u = up.getChannelPointer (0);
            for (size_t j = 0; j < up.getNumSamples(); ++j) u[j] = preamp (u[j]);
            os1.processSamplesDown (block);
        }

        // --- base rate: tone, EQ, compressor, volume
        for (int i = 0; i < n; ++i)
        {
            float s = x[i];
            s = bassF.process (s); s = midF.process (s); s = trebF.process (s);
            s = sh0.process (s); s = sh1.process (s); s = sh2.process (s);
            for (auto& b : eq) s = b.process (s);
            if (compOn)
            {
                const float m = std::abs (s);
                compEnv += (m > compEnv ? compAtk : compRel) * (m - compEnv);
                const float over = 20.0f * std::log10 (compEnv + 1e-6f) - compThr;
                const float gr = over > 0.f ? over * (1.f - 1.f / compRatio) : 0.f;
                s *= dbToLin (-gr) * compMakeup;
            }
            s *= volSm.getNextValue();
            x[i] = s;
            if (diPost) diPost[i] = s;
        }

        // --- 4x oversampled power stage
        {
            float* ch[1] = { x };
            juce::dsp::AudioBlock<float> block (ch, 1, (size_t) n);
            auto up = os2.processSamplesUp (block);
            float* u = up.getChannelPointer (0);
            for (size_t j = 0; j < up.getNumSamples(); ++j) u[j] = powerStage (u[j]);
            os2.processSamplesDown (block);
        }
        for (int i = 0; i < n; ++i) if (! std::isfinite (x[i])) x[i] = 0.0f;
    }

private:
    struct Voice
    {
        int gainKnob;                 // k index (0-based) driving preamp gain, -1 = fixed
        float g1Min, g1Max, g2Db, g3Db;
        bool stage3;
        float bias1, bias2, bias3, scale;
        int volKnob, masterKnob;      // -1 = none
        float powerDb, trimDb, inHP;
        bool hasMute, hasHiGain; float hiGainDb;
    };

    static const Voice& voice (int m)
    {
        //                  gk  g1min g1max  g2   g3  st3   b1    b2    b3   scale vol mst  powDb trim  inHP  mute hiG hiDb
        static const Voice v[kNumAmps] = {
            /* M-Pulse  */ { 0,  0,   24,    8,   0, false, .16f, .10f, 0,   .85f, -1,  6,  10,   -8,  28,  false, false, 0 },
            /* WalkAbt  */ { 0,  0,   22,    8,   0, false, .15f, .10f, 0,   .85f, -1,  6,  10,   -8,  30,  false, false, 0 },
            /* M9       */ { 0,  0,   26,    8,   0, false, .18f, .12f, 0,   .85f, -1,  6,  10,   -8,  32,  false, false, 0 },
            /* LH500    */ { 1,  0,   22,    6,   0, false, .12f, .08f, 0,   .80f, -1, -1,   1,   -8,  30,  false, false, 0 },
            /* HA3500   */ { 0,  0,   12,    0,   0, false, .05f, .03f, 0,   .90f, -1,  6,  12,    4,  25,  false, false, 0 },
            /* Shuttle  */ { 0,  0,   30,   10,   0, false, .03f, .02f, 0,   .80f,  1, -1,   3,    0,  30,  true,  false, 0 },
            /* Stream.  */ { 0,  0,   24,    8,   6, true,  .20f, .14f, .10f, .80f,  1,  6,  10,    6,  28,  true,  true, 10 },
        };
        return v[std::clamp (m, 0, kNumAmps - 1)];
    }
    static bool hybrid (const Voice& v) { return v.g2Db == 0.0f && v.gainKnob == 0 && v.g1Max == 12.0f; }   // HA3500
    static float taper (float k) { return dbToLin (-48.0f * (1.0f - k) * (1.0f - k)); }
    static float sweep (float k01, double lo, double hi) { return (float) (lo * std::pow (hi / lo, (double) k01)); }
    static float soloDb (const Params& p, int model) { return (model == 0 && p.w[5] > 0.5f) ? (p.k[1] - 5.0f) * 2.0f : 0.0f; }
    static bool compEnabled (const Params& p, int model)
    {
        if (model == 0 || model == 2) return p.w[4] > 0.5f;
        return model == 4 && p.k[7] > 0.2f;
    }

    inline float preamp (float in) noexcept
    {
        const Voice& v = *cur;
        if (hybrid (v))   // HA3500-style: tube and solid-state paths blended by their own level knobs
        {
            const float a = c1.process (triode (in * g1Sm.getNextValue(), v.bias1) * v.scale);
            const float b = fastTanh (in * 2.0f) * 0.5f;
            return a * lvlASm.getNextValue() + b * lvlBSm.getNextValue();
        }
        float s = triode (in * g1Sm.getNextValue(), v.bias1) * v.scale;
        s = c1.process (s);
        s = triode (s * g2Sm.getNextValue(), v.bias2) * v.scale;
        s = c2.process (s);
        if (v.stage3) { s = triode (s * g3Sm.getNextValue(), v.bias3) * v.scale; s = c3.process (s); }
        return s;
    }

    inline float powerStage (float in) noexcept
    {
        float a = in * masterSm.getNextValue();
        const float a2 = a * a;
        float y = a / std::sqrt (std::sqrt (1.0f + a2 * a2));     // stiff supply, hard knee
        if (limiter) y = fastTanh (y * 1.4f) * 0.75f;
        return outDC.process (y);
    }

    void updateFilters (const Params& p, const Voice& v)
    {
        const int model = std::clamp ((int) p.model, 0, kNumAmps - 1);
        auto K  = [&] (int i) { return p.k[i] * 0.1f; };
        auto dB = [&] (int i, double range) { return (double) (K (i) - 0.5f) * 2.0 * range; };
        auto S  = [&] (int i) { return (double) p.s[i]; };

        inHP.setHighPass (fs, v.inHP, 0.7071);
        brightF.setHighShelf (fs, 3500.0, 0.7, model == 3 && p.w[2] > 0.5f ? 6.0 : 0.0);
        bassF.setLowShelf (fs, 65, 0.7, 0); midF.setPeak (fs, 500, 0.6, 0); trebF.setHighShelf (fs, 3000, 0.7, 0);
        sh0.setPeak (fs, 1000, 1, 0); sh1.setPeak (fs, 1000, 1, 0); sh2.setPeak (fs, 1000, 1, 0);
        for (auto& b : eq) b.setPeak (fs, 1000, 1, 0);
        const bool eqOn = p.w[3] > 0.5f;

        switch (model)
        {
            case 0:   // M-Pulse 600 style: active bass/treble, passive mid, 5-band semi-parametric EQ
            {
                bassF.setLowShelf (fs, 65, 0.7, dB (2, 15)); midF.setPeak (fs, 450, 0.55, dB (3, 9));
                trebF.setHighShelf (fs, 3000, 0.7, dB (4, 15));
                static const double lo[5] = { 30, 90, 250, 900, 4000 }, hi[5] = { 40, 120, 400, 1400, 6000 };
                if (eqOn) for (int i = 0; i < 5; ++i) eq[(size_t) i].setPeak (fs, sweep (p.f[i] * 0.1f, lo[i], hi[i]), 1.1, S (i));
                break;
            }
            case 1:   // WalkAbout style: 3-band semi-parametric EQ with wide sweeps
            {
                bassF.setLowShelf (fs, 60, 0.7, dB (2, 15)); midF.setPeak (fs, 400, 0.55, dB (3, 9));
                trebF.setHighShelf (fs, 2500, 0.7, dB (4, 15));
                static const double lo[3] = { 30, 200, 1200 }, hi[3] = { 300, 2000, 12000 };
                if (eqOn) for (int i = 0; i < 3; ++i) eq[(size_t) i].setPeak (fs, sweep (p.f[i] * 0.1f, lo[i], hi[i]), 1.0, S (i));
                break;
            }
            case 2:   // M9 Carbine style: Deep, passive mid, 5 voices, 9-band graphic
            {
                bassF.setLowShelf (fs, 65, 0.7, dB (2, 15)); midF.setPeak (fs, 500, 0.55, dB (3, 9));
                trebF.setHighShelf (fs, 3200, 0.7, dB (4, 15));
                if (p.w[1] > 0.5f) sh0.setLowShelf (fs, 40, 0.7, 6.0);
                switch ((int) p.sel)
                {
                    case 1: sh1.setPeak (fs, 150, 0.8, 4.0);  sh2.setHighShelf (fs, 4000, 0.7, -4.0); break;           // vintage
                    case 2: sh0.setLowShelf (fs, 80, 0.7, 3.0 + (p.w[1] > 0.5f ? 3.0 : 0.0));
                            sh1.setPeak (fs, 500, 0.7, -6.0); sh2.setHighShelf (fs, 3000, 0.7, 3.0); break;           // modern scoop
                    case 3: sh1.setPeak (fs, 800, 0.8, 5.0); break;                                                    // mid push
                    case 4: sh1.setPeak (fs, 250, 0.8, -2.0); sh2.setHighShelf (fs, 3000, 0.7, 6.0); break;           // bright attack
                    default: break;
                }
                static const double fr[9] = { 33, 66, 132, 264, 528, 1056, 2112, 4224, 8448 };
                if (eqOn) for (int i = 0; i < 9; ++i) eq[(size_t) i].setPeak (fs, fr[i], 1.4, S (i));
                break;
            }
            case 3:   // LH500 style: Fender-like stack, pronounced low-mids, bright switch
            {
                bassF.setLowShelf (fs, 60, 0.7, dB (2, 12)); midF.setPeak (fs, 420, 0.8, dB (3, 12));
                trebF.setHighShelf (fs, 3500, 0.7, dB (4, 12));
                sh1.setPeak (fs, 250, 1.0, 2.0);
                break;
            }
            case 4:   // HA3500 style: contour shelves + 10-band graphic
            {
                sh0.setLowShelf (fs, 100, 0.7, dB (8, 18)); sh2.setHighShelf (fs, 10000, 0.7, dB (9, 18));
                static const double fr[10] = { 30, 64, 125, 250, 500, 1000, 2000, 3000, 5000, 8000 };
                if (eqOn) for (int i = 0; i < 10; ++i) eq[(size_t) i].setPeak (fs, fr[i], 1.5, S (i));
                break;
            }
            case 5:   // Shuttle 6.0 style: active EQ with parametric mid + 3 signal-shape switches
            {
                bassF.setLowShelf (fs, 70, 0.7, dB (2, 15)); midF.setPeak (fs, sweep (K (5), 150, 2000), 1.0, dB (3, 15));
                trebF.setHighShelf (fs, 4000, 0.7, dB (4, 15));
                if (p.w[1] > 0.5f) sh0.setLowShelf (fs, 55, 0.7, 6.0);
                if (p.w[2] > 0.5f) sh1.setPeak (fs, 500, 0.7, -8.0);
                if (p.w[4] > 0.5f) sh2.setHighShelf (fs, 5000, 0.7, 6.0);
                break;
            }
            default:  // Streamliner 900 style: Baxandall bass/treble + tube-driven mid with 3 frequencies
            {
                static const double mf[3] = { 220, 600, 2500 };
                bassF.setLowShelf (fs, 60, 0.7, dB (2, 15)); trebF.setHighShelf (fs, 4000, 0.7, dB (4, 15));
                midF.setPeak (fs, mf[std::clamp ((int) p.sel, 0, 2)], 0.9, dB (3, 12));
                break;
            }
        }
    }

    double fs = 44100.0, osFs = 176400.0;
    juce::dsp::Oversampling<float> os1 { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    juce::dsp::Oversampling<float> os2 { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    juce::SmoothedValue<float> inGain, volSm, g1Sm, g2Sm, g3Sm, lvlASm, lvlBSm, masterSm;
    Biquad inHP, brightF, bassF, midF, trebF, sh0, sh1, sh2, eq[10];
    DCBlock c1, c2, c3, outDC;
    const Voice* cur = &voice (0);
    float compEnv = 0, compAtk = .01f, compRel = .001f, compThr = 0, compRatio = 2, compMakeup = 1;
    bool compOn = false, limiter = false, firstBlock = true, haveParams = false;
    Params lastParams;
};
} // namespace tube
