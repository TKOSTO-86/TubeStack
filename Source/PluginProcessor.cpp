#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TubeStackProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using Range = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto knob = [&] (const juce::String& id, const juce::String& name, float def)
    { layout.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, Range (0.0f, 10.0f, 0.1f), def)); };
    auto dbKnob = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    { layout.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, Range (lo, hi, 0.1f), def,
                                       juce::AudioParameterFloatAttributes().withLabel ("dB"))); };
    auto toggle = [&] (const juce::String& id, const juce::String& name, bool def)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    { layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };

    // --- amp
    juce::StringArray ampNames;
    for (int i = 0; i < tube::kNumAmps; ++i) ampNames.add (tube::ampModel (i).name);
    choice ("amp", "Amp Model", ampNames, 0);
    dbKnob ("input", "Input", -12.0f, 12.0f, 0.0f);
    knob ("gain", "Gain", 5.0f);   knob ("bass", "Bass", 5.0f);       knob ("mid", "Mid", 5.0f);
    knob ("treble", "Treble", 5.0f); knob ("presence", "Presence", 5.0f);
    knob ("power", "Power", 4.0f); knob ("sag", "Sag", 3.0f);
    dbKnob ("output", "Output", -24.0f, 12.0f, 0.0f);
    toggle ("bright", "Bright", false);
    toggle ("shape", "Shape", false);
    for (int i = 0; i < 5; ++i)
        dbKnob ("geq" + juce::String (i + 1), "EQ Band " + juce::String (i + 1), -12.0f, 12.0f, 0.0f);
    choice ("inch", "Input Channel", { "Left", "Right", "Left + Right" }, 0);

    // --- cabinet + mic
    juce::StringArray cabNames, micNames;
    for (int i = 0; i < tube::kNumCabs; ++i) cabNames.add (tube::cabModel (i).name);
    for (int i = 0; i < tube::kNumMics; ++i) micNames.add (tube::micModel (i).name);
    toggle ("cab", "Cab On", true);
    choice ("cabtype", "Cabinet", cabNames, 2);
    choice ("mictype", "Microphone", micNames, 1);
    knob ("micpos", "Mic Position", 3.0f);
    knob ("micdist", "Mic Distance", 3.0f);

    // --- pedalboard slots
    juce::StringArray fxNames;
    for (int i = 0; i < tube::kNumFx; ++i) fxNames.add (tube::fxInfo (i).name);
    for (int s = 1; s <= kNumSlots; ++s)
    {
        const juce::String n (s), id = "s" + n;
        choice (id + "type", "Slot " + n + " Effect", fxNames, 0);
        toggle (id + "on", "Slot " + n + " On", true);
        for (int k = 1; k <= 3; ++k) knob (id + "p" + juce::String (k), "Slot " + n + " Knob " + juce::String (k), 5.0f);
    }
    return layout;
}

TubeStackProcessor::TubeStackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    auto g = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pInput = g ("input"); pGain = g ("gain"); pBass = g ("bass"); pMid = g ("mid"); pTreble = g ("treble");
    pPresence = g ("presence"); pPower = g ("power"); pSag = g ("sag"); pOutput = g ("output");
    pAmp = g ("amp"); pBright = g ("bright"); pShape = g ("shape"); pInCh = g ("inch");
    pCabOn = g ("cab"); pCab = g ("cabtype"); pMic = g ("mictype"); pMicPos = g ("micpos"); pMicDist = g ("micdist");
    for (int i = 0; i < 5; ++i) pGeq[i] = g ("geq" + juce::String (i + 1));
    for (int s = 0; s < kNumSlots; ++s)
    {
        const juce::String id = "s" + juce::String (s + 1);
        pType[s] = g (id + "type"); pOn[s] = g (id + "on");
        for (int k = 0; k < 3; ++k) pK[s][(size_t) k] = g (id + "p" + juce::String (k + 1));
    }
}

bool TubeStackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    if (in != layouts.getMainOutputChannelSet()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void TubeStackProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = std::max (1, samplesPerBlock);
    monoBuf.setSize (1, maxBlock);
    stereoBuf.setSize (2, maxBlock);
    amp.prepare (sampleRate, maxBlock);
    cab.prepare (sampleRate);
    for (int s = 0; s < kNumSlots; ++s)
    {
        lastType[(size_t) s] = 0;
        for (int t = 1; t < tube::kNumFx; ++t)
        {
            auto& slot = fx[(size_t) s][(size_t) t];
            slot = tube::createFx (t);
            if (slot) { slot->prepare (sampleRate); slot->reset(); }
        }
    }
    setLatencySamples (amp.getLatencySamples());
}

void TubeStackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels(), n = buffer.getNumSamples();
    for (int ch = nIn; ch < nOut; ++ch) buffer.clear (ch, 0, n);
    if (nIn == 0) return;

    tube::Amp::Params p;
    p.inputDb = get (pInput);
    p.gain = get (pGain) * 0.1f;     p.bass = get (pBass) * 0.1f;   p.mid = get (pMid) * 0.1f;
    p.treble = get (pTreble) * 0.1f; p.presence = get (pPresence) * 0.1f;
    p.power = get (pPower) * 0.1f;   p.sag = get (pSag) * 0.1f;     p.outputDb = get (pOutput);
    p.model = (int) get (pAmp); p.bright = get (pBright) > 0.5f; p.shape = get (pShape) > 0.5f;
    for (int i = 0; i < 5; ++i) p.geq[i] = get (pGeq[i]);

    const bool cabOn = get (pCabOn) > 0.5f;
    cab.update ((int) get (pCab), (int) get (pMic), get (pMicPos) * 0.1f, get (pMicDist) * 0.1f);
    const int sel = (int) get (pInCh);

    // resolve the slots once per block
    tube::Fx* active[kNumSlots] = {};
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int type = (int) get (pType[s]);
        if (type != lastType[(size_t) s])
        {
            lastType[(size_t) s] = type;
            if (auto* f = fx[(size_t) s][(size_t) type].get()) f->reset();
        }
        if (type > 0 && get (pOn[s]) > 0.5f)
        {
            if (auto* f = fx[(size_t) s][(size_t) type].get())
            {
                f->setParams (get (pK[s][0]) * 0.1f, get (pK[s][1]) * 0.1f, get (pK[s][2]) * 0.1f);
                active[s] = f;
            }
        }
    }

    int done = 0;
    while (done < n)
    {
        const int c = std::min (maxBlock, n - done);
        float* m = monoBuf.getWritePointer (0);
        const float* l = buffer.getReadPointer (0) + done;
        const float* r = buffer.getReadPointer (nIn > 1 ? 1 : 0) + done;
        for (int i = 0; i < c; ++i)
            m[i] = (sel == 0) ? l[i] : (sel == 1) ? r[i] : 0.5f * (l[i] + r[i]);

        for (int s = 0; s < 4; ++s)                              // pedals -> amp
            if (active[s]) for (int i = 0; i < c; ++i) m[i] = active[s]->tick (m[i]);

        amp.process (m, c, p);
        if (cabOn) for (int i = 0; i < c; ++i) m[i] = cab.process (m[i]);

        float* sl = stereoBuf.getWritePointer (0);
        float* sr = stereoBuf.getWritePointer (1);
        for (int i = 0; i < c; ++i) sl[i] = sr[i] = m[i];
        for (int s = 4; s < kNumSlots; ++s)                      // post effects (stereo)
            if (active[s]) for (int i = 0; i < c; ++i) active[s]->tickStereo (sl[i], sr[i]);

        for (int ch = 0; ch < nOut; ++ch)
        {
            float* o = buffer.getWritePointer (ch) + done;
            if (nOut == 1) for (int i = 0; i < c; ++i) o[i] = 0.5f * (sl[i] + sr[i]);
            else juce::FloatVectorOperations::copy (o, ch == 0 ? sl : sr, c);
        }
        done += c;
    }
}

juce::AudioProcessorEditor* TubeStackProcessor::createEditor() { return new TubeStackEditor (*this); }

void TubeStackProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void TubeStackProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TubeStackProcessor(); }
