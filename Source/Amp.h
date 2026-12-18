#pragma once
#include "DspCommon.h"

namespace tube
{
constexpr int kNumAmps = 5;

struct AmpModel
{
    const char* name;
    bool  bass;
    float g1Db, g2Base, g2Range;          // preamp gain staging (dB)
    float bias1, bias2, stageScale;       // triode operating points
    float inHP, splitHz, lowBlend;        // input HPF, bass band split (0 = off), clean-low blend
    float bassHz, midHz, midQ, trebHz;    // tone stack voicing
    float powerBase, powerRange, biasPower;
    bool  classD;                         // clean, high-headroom power stage (no tube sag)
    float sagScale;
};

inline const AmpModel& ampModel (int i)
{
    static const AmpModel models[kNumAmps] = {
        { "Tube Stack - Guitar",            false, 26, 6, 12, .20f, .12f, .8f,  80,   0,  0.0f, 110, 550, .8f, 3200, -6, 24, .08f, false, 1.0f },
        { "Tube Stack - Bass",              true,  26, 6, 12, .20f, .12f, .8f,  30, 220,  0.7f,  80, 650, .8f, 2200, -6, 24, .08f, false, 1.0f },
        { "M-Pulse style (warm class-D)",   true,  20, 4, 10, .14f, .08f, .85f, 30, 200,  0.85f, 70, 500, .7f, 2800, -4, 18, .05f, true,  0.15f },
        { "Carbine style (modern, tight)",  true,  26, 6, 12, .22f, .14f, .8f,  30, 250,  0.7f,  80, 800, .9f, 3500, -3, 20, .06f, true,  0.20f },
        { "Big Block style (heavy)",        true,  32, 8, 14, .25f, .18f, .8f,  28, 180,  0.95f, 60, 400, .8f, 2000, -2, 22, .10f, true,  0.30f },
    };
    return models[std::clamp (i, 0, kNumAmps - 1)];
}

/** Mono amp head: bright -> preamp -> (bass split) -> tone stack -> shape -> power amp -> presence -> 5-band EQ. */
class Amp
{
public:
    struct Params
    {
        float inputDb = 0, gain = .5f, bass = .5f, mid = .5f, treble = .5f;   // 0..1
        float presence = .5f, power = .5f, sag = .3f, outputDb = 0;
        int   model = 0;
        bool  bright = false, shape = false;
        float geq[5] = { 0, 0, 0, 0, 0 };                                      // dB

        bool operator== (const Params& o) const noexcept
        {
            for (int i = 0; i < 5; ++i) if (geq[i] != o.geq[i]) return false;
            return inputDb == o.inputDb && gain == o.gain && bass == o.bass && mid == o.mid && treble == o.treble
                && presence == o.presence && power == o.power && sag == o.sag && outputDb == o.outputDb
                && model == o.model && bright == o.bright && shape == o.shape;
        }
    };

    void prepare (double sampleRate, int maxBlockSize)
    {
        fs = sampleRate; osFs = fs * 4.0;
        os.initProcessing ((size_t) std::max (1, maxBlockSize));
        inGain.reset (fs, 0.03); outGain.reset (fs, 0.03);
        g1Sm.reset (osFs, 0.03); g2Sm.reset (osFs, 0.03); powerSm.reset (osFs, 0.03);
        couple1.setCutoff (osFs, 25.0); couple2.setCutoff (osFs, 20.0); outDC.setCutoff (osFs, 15.0);
        sagAtk = 1.0f - (float) std::exp (-1.0 / (0.003 * osFs));
        sagRel = 1.0f - (float) std::exp (-1.0 / (0.150 * osFs));
        firstBlock = true; haveParams = false;
        reset();
    }

    void reset()
    {
        os.reset();
        for (auto* f : { &inHP, &xo1, &xo2, &brightF, &bassF, &midF, &trebF, &presF,
                         &shLow, &shMid, &shHigh, &g0, &g1, &g2, &g3, &g4 })
            f->reset();
        couple1.reset(); couple2.reset(); outDC.reset();
        sagEnv = 0.0f;
    }

    int getLatencySamples() const { return (int) std::lround (os.getLatencyInSamples()); }

    void process (float* x, int n, const Params& p)
    {
        if (! haveParams || ! (p == lastParams)) { updateFilters (p); lastParams = p; haveParams = true; }
        const AmpModel& m = ampModel (p.model);

        const float tIn = dbToLin (p.inputDb), tOut = dbToLin (p.outputDb - 4.0f);
        const float tG1 = dbToLin (p.gain * m.g1Db), tG2 = dbToLin (m.g2Base + p.gain * m.g2Range);
        const float tPow = dbToLin (m.powerBase + p.power * m.powerRange);

        if (firstBlock)
        {
            inGain.setCurrentAndTargetValue (tIn); outGain.setCurrentAndTargetValue (tOut);
            g1Sm.setCurrentAndTargetValue (tG1);   g2Sm.setCurrentAndTargetValue (tG2);
            powerSm.setCurrentAndTargetValue (tPow);
            firstBlock = false;
        }
        inGain.setTargetValue (tIn); outGain.setTargetValue (tOut);
        g1Sm.setTargetValue (tG1);   g2Sm.setTargetValue (tG2);
        powerSm.setTargetValue (tPow);

        powerComp = 1.0f / std::pow (tPow, 0.35f);
        sagAmount = p.sag * m.sagScale;
        split = m.splitHz > 0.0f; lowBlend = m.lowBlend; bias1 = m.bias1; bias2 = m.bias2;
        stageScale = m.stageScale; biasPower = m.biasPower; classD = m.classD;

        for (int i = 0; i < n; ++i)
            x[i] = inHP.process (x[i] * inGain.getNextValue());

        float* chans[1] = { x };
        juce::dsp::AudioBlock<float> block (chans, 1, (size_t) n);
        auto up = os.processSamplesUp (block);
        float* u = up.getChannelPointer (0);
        const size_t un = up.getNumSamples();
        for (size_t j = 0; j < un; ++j) u[j] = processOversampled (u[j]);
        os.processSamplesDown (block);

        for (int i = 0; i < n; ++i)
        {
            float s = x[i];
            s = g0.process (s); s = g1.process (s); s = g2.process (s); s = g3.process (s); s = g4.process (s);
            s *= outGain.getNextValue();
            x[i] = std::isfinite (s) ? s : 0.0f;
        }
    }

private:
    inline float processOversampled (float in) noexcept
    {
        in = brightF.process (in);
        float hi = in, lo = 0.0f;
        if (split) { lo = xo2.process (xo1.process (in)); hi = in - lo; }

        float s = triode (hi * g1Sm.getNextValue(), bias1) * stageScale;
        s = couple1.process (s);
        s = triode (s * g2Sm.getNextValue(), bias2) * stageScale;
        s = couple2.process (s);
        if (split) s += lo * lowBlend;

        s = bassF.process (s); s = midF.process (s); s = trebF.process (s);
        s = shLow.process (s); s = shMid.process (s); s = shHigh.process (s);

        const float a = s * powerSm.getNextValue();
        float y;
        if (classD)
        {
            const float v = a;                             // stiff supply: no sag, harder knee
            const float v2 = v * v;
            y = v / std::sqrt (std::sqrt (1.0f + v2 * v2)) * powerComp;
        }
        else
        {
            const float mag = std::abs (a);
            sagEnv += (mag > sagEnv ? sagAtk : sagRel) * (mag - sagEnv);
            y = triode (a / (1.0f + sagAmount * 0.8f * sagEnv), biasPower) * powerComp;
        }
        y = outDC.process (y);
        return presF.process (y);
    }

    void updateFilters (const Params& p)
    {
        const AmpModel& m = ampModel (p.model);
        auto knobDb = [] (float v) { return (double) (v - 0.5f) * 24.0; };

        inHP.setHighPass (fs, m.inHP, 0.7071);
        xo1.setLowPass (osFs, m.splitHz > 0 ? m.splitHz : 220.0, 0.7071);
        xo2.setLowPass (osFs, m.splitHz > 0 ? m.splitHz : 220.0, 0.7071);
        brightF.setHighShelf (osFs, 2800.0, 0.7, p.bright ? 6.0 : 0.0);
        bassF.setLowShelf  (osFs, m.bassHz, 0.7, knobDb (p.bass));
        midF.setPeak       (osFs, m.midHz, m.midQ, knobDb (p.mid));
        trebF.setHighShelf (osFs, m.trebHz, 0.7, knobDb (p.treble));
        presF.setHighShelf (osFs, 5000.0, 0.7, (double) p.presence * 9.0);

        // "Shape": scooped mids with extra lows and highs
        shLow.setLowShelf   (osFs, 90.0,  0.7, p.shape ? 4.0 : 0.0);
        shMid.setPeak       (osFs, 500.0, 0.7, p.shape ? -5.0 : 0.0);
        shHigh.setHighShelf (osFs, 4000.0, 0.7, p.shape ? 4.0 : 0.0);

        g0.setPeak (fs,   80.0, 1.0, p.geq[0]);
        g1.setPeak (fs,  250.0, 1.0, p.geq[1]);
        g2.setPeak (fs,  800.0, 1.0, p.geq[2]);
        g3.setPeak (fs, 2500.0, 1.0, p.geq[3]);
        g4.setPeak (fs, 6000.0, 1.0, p.geq[4]);
    }

    double fs = 44100.0, osFs = 176400.0;
    juce::dsp::Oversampling<float> os { 1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true };
    juce::SmoothedValue<float> inGain, outGain, g1Sm, g2Sm, powerSm;
    Biquad inHP, xo1, xo2, brightF, bassF, midF, trebF, presF, shLow, shMid, shHigh, g0, g1, g2, g3, g4;
    DCBlock couple1, couple2, outDC;

    float sagEnv = 0, sagAtk = .01f, sagRel = .0001f, sagAmount = 0, powerComp = 1;
    float lowBlend = .7f, bias1 = .2f, bias2 = .12f, stageScale = .8f, biasPower = .08f;
    bool split = false, classD = false, firstBlock = true, haveParams = false;
    Params lastParams;
};
} // namespace tube
