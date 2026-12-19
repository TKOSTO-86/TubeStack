#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TubeStackProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using Range = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto knob = [&] (const juce::String& id, const juce::String& name, float def, float lo = 0.0f, float hi = 10.0f, const char* unit = "")
    { layout.add (std::make_unique<F> (juce::ParameterID { id, 1 }, name, Range (lo, hi, 0.1f), def,
                                       juce::AudioParameterFloatAttributes().withLabel (unit))); };
    auto toggle = [&] (const juce::String& id, const juce::String& name, bool def)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    auto choice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    { layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };

    // --- global
    knob ("input",  "Input Trim", 0.0f, -12.0f, 12.0f, "dB");
    knob ("output", "Output",     0.0f, -24.0f, 12.0f, "dB");
    choice ("inch", "Input Channel", { "Left", "Right", "Left + Right" }, 0);
    toggle ("tuner", "Tuner (mutes output)", false);
    knob ("tuneref", "Tuner Reference", 440.0f, 430.0f, 450.0f, "Hz");
    choice ("dimode", "DI Mode", { "Off", "Pre-EQ (clean)", "Post-EQ (preamp)" }, 0);
    knob ("dilevel", "DI Level", 5.0f);
    knob ("diblend", "DI / Cab Blend", 5.0f);
    toggle ("displit", "DI Split (L = DI, R = Amp)", false);

    // --- amp
    juce::StringArray ampNames;
    for (int i = 0; i < tube::kNumAmps; ++i) ampNames.add (tube::ampSpec (i).name);
    choice ("amp", "Amp Model", ampNames, 0);
    for (int i = 1; i <= 10; ++i) knob ("k" + juce::String (i), "Amp Knob " + juce::String (i), i == 8 ? 2.0f : 5.0f);
    for (int i = 1; i <= 5; ++i)  knob ("f" + juce::String (i), "Amp Freq " + juce::String (i), 3.0f);
    for (int i = 1; i <= 10; ++i) knob ("s" + juce::String (i), "Amp Slider " + juce::String (i), 0.0f, -15.0f, 15.0f, "dB");
    for (int i = 1; i <= 6; ++i)  toggle ("w" + juce::String (i), "Amp Switch " + juce::String (i), i == 4);
    choice ("sel", "Amp Selector", { "1", "2", "3", "4", "5" }, 0);

    // --- cabinet, mic, room
    juce::StringArray cabNames, micNames, roomNames;
    for (int i = 0; i < tube::kNumCabs; ++i) cabNames.add (tube::cabModel (i).name);
    for (int i = 0; i < tube::kNumMics; ++i) micNames.add (tube::micModel (i).name);
    for (int i = 0; i < tube::RoomMic::kNumRooms; ++i) roomNames.add (tube::RoomMic::roomName (i));
    toggle ("cab", "Cab On", true);
    choice ("cabtype", "Cabinet", cabNames, 0);
    choice ("mictype", "Microphone", micNames, 2);
    knob ("micpos", "Mic Position", 3.0f);
    knob ("micdist", "Mic Distance", 3.0f);
    knob ("tweeter", "Tweeter", 5.0f);
    knob ("roomlevel", "Room Mic Level", 0.0f);
    choice ("roomtype", "Room Type", roomNames, 1);
    knob ("roomdist", "Room Distance", 4.0f);
    knob ("roomtone", "Room Tone", 5.0f);

    // --- pedalboard slots
    juce::StringArray fxNames;
    for (int i = 0; i < tube::kNumFx; ++i) fxNames.add (tube::fxInfo (i).name);
    for (int s = 1; s <= kNumSlots; ++s)
    {
        const juce::String n (s), id = "s" + n;
        choice (id + "type", "Slot " + n + " Effect", fxNames, 0);
        toggle (id + "on", "Slot " + n + " On", true);
        for (int k = 1; k <= tube::kMaxKnobs; ++k) knob (id + "p" + juce::String (k), "Slot " + n + " Knob " + juce::String (k), 5.0f);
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
    pInput = g ("input"); pOutput = g ("output"); pInCh = g ("inch"); pAmp = g ("amp"); pSel = g ("sel");
    pTuner = g ("tuner"); pTuneRef = g ("tuneref");
    pDiMode = g ("dimode"); pDiLevel = g ("dilevel"); pDiBlend = g ("diblend"); pDiSplit = g ("displit");
    pCabOn = g ("cab"); pCab = g ("cabtype"); pMic = g ("mictype"); pMicPos = g ("micpos"); pMicDist = g ("micdist");
    pTweeter = g ("tweeter"); pRoomLevel = g ("roomlevel"); pRoomType = g ("roomtype");
    pRoomDist = g ("roomdist"); pRoomTone = g ("roomtone");
    for (int i = 0; i < 10; ++i) { pK[i] = g ("k" + juce::String (i + 1)); pS[i] = g ("s" + juce::String (i + 1)); }
    for (int i = 0; i < 5; ++i) pF[i] = g ("f" + juce::String (i + 1));
    for (int i = 0; i < 6; ++i) pW[i] = g ("w" + juce::String (i + 1));
    for (int s = 0; s < kNumSlots; ++s)
    {
        const juce::String id = "s" + juce::String (s + 1);
        pType[s] = g (id + "type"); pOn[s] = g (id + "on");
        for (int k = 0; k < tube::kMaxKnobs; ++k) pKnob[s][k] = g (id + "p" + juce::String (k + 1));
    }
}

bool TubeStackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    if (in != layouts.getMainOutputChannelSet()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void TubeStackProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    maxBlock = std::max (1, samplesPerBlock);
    monoBuf.setSize (1, maxBlock); diBuf.setSize (1, maxBlock); stereoBuf.setSize (2, maxBlock);
    amp.prepare (sr, maxBlock); cab.prepare (sr); room.prepare (sr); tuner.setSampleRate (sr);
    ampLatency = amp.getLatencySamples(); postLatency = amp.getPostEqLatencySamples();
    diPreDelay.init (ampLatency + 8); diPostDelay.init (postLatency + 8);
    outSm.reset (sr, 0.03); outSm.setCurrentAndTargetValue (tube::dbToLin (get (pOutput)));
    for (int s = 0; s < kNumSlots; ++s)
    {
        lastType[(size_t) s] = 0;
        for (int t = 1; t < tube::kNumFx; ++t)
        {
            auto& slot = fx[(size_t) s][(size_t) t];
            slot = tube::createFx (t);
            if (slot) { slot->prepare (sr); slot->reset(); }
        }
    }
    setLatencySamples (ampLatency);
}

void TubeStackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels(), n = buffer.getNumSamples();
    for (int ch = nIn; ch < nOut; ++ch) buffer.clear (ch, 0, n);
    if (nIn == 0) return;

    const int sel = (int) get (pInCh);
    const bool tunerOn = get (pTuner) > 0.5f;

    // --- amp parameters
    tube::Amp::Params ap;
    for (int i = 0; i < 10; ++i) { ap.k[i] = get (pK[i]); ap.s[i] = get (pS[i]); }
    for (int i = 0; i < 5; ++i) ap.f[i] = get (pF[i]);
    for (int i = 0; i < 6; ++i) ap.w[i] = get (pW[i]);
    ap.sel = get (pSel); ap.model = get (pAmp); ap.inputDb = get (pInput);

    cab.update ((int) get (pCab), (int) get (pMic), get (pMicPos) * 0.1f, get (pMicDist) * 0.1f, get (pTweeter) * 0.1f);
    room.set ((int) get (pRoomType), get (pRoomDist) * 0.1f, get (pRoomTone) * 0.1f);
    const bool cabOn = get (pCabOn) > 0.5f;
    const float roomLevel = get (pRoomLevel) * 0.1f;
    const int diMode = (int) get (pDiMode);
    const float diLevel = get (pDiLevel) * 0.2f, diBlend = get (pDiBlend) * 0.1f;
    const bool split = get (pDiSplit) > 0.5f && diMode > 0;
    outSm.setTargetValue (tube::dbToLin (get (pOutput)));

    // --- resolve slots once per block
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
            if (auto* f = fx[(size_t) s][(size_t) type].get())
            {
                float p[tube::kMaxKnobs];
                for (int k = 0; k < tube::kMaxKnobs; ++k) p[k] = get (pKnob[s][k]) * 0.1f;
                f->setAll (p);
                active[s] = f;
            }
    }

    int done = 0;
    while (done < n)
    {
        const int c = std::min (maxBlock, n - done);
        float* m = monoBuf.getWritePointer (0);
        float* di = diBuf.getWritePointer (0);
        const float* l = buffer.getReadPointer (0) + done;
        const float* r = buffer.getReadPointer (nIn > 1 ? 1 : 0) + done;
        for (int i = 0; i < c; ++i)
            m[i] = (sel == 0) ? l[i] : (sel == 1) ? r[i] : 0.5f * (l[i] + r[i]);

        tuner.push (m, c);
        float* sl = stereoBuf.getWritePointer (0);
        float* sr = stereoBuf.getWritePointer (1);

        if (tunerOn)
        {
            for (int i = 0; i < c; ++i) sl[i] = sr[i] = 0.0f;
        }
        else
        {
            for (int s = 0; s < 4; ++s)                                  // pedals -> amp
                if (active[s]) for (int i = 0; i < c; ++i) m[i] = active[s]->tick (m[i]);

            // DI pre-EQ tap (delayed to line up with the amp's oversampling latency)
            if (diMode == 1) for (int i = 0; i < c; ++i) { diPreDelay.push (m[i]); di[i] = diPreDelay.read ((float) std::max (1, ampLatency)); }

            amp.process (m, c, ap, di);

            if (diMode == 2)
                for (int i = 0; i < c; ++i) { diPostDelay.push (di[i]); di[i] = diPostDelay.read ((float) std::max (1, postLatency)); }

            for (int i = 0; i < c; ++i)                                   // cab + mic + room mic
            {
                const float dry = cabOn ? cab.process (m[i]) : m[i];
                float wl = 0, wr = 0;
                if (roomLevel > 0.001f) room.process (dry, wl, wr);
                sl[i] = dry + wl * roomLevel * 2.0f;
                sr[i] = dry + wr * roomLevel * 2.0f;
            }
            for (int s = 4; s < kNumSlots; ++s)                           // post effects (stereo)
                if (active[s]) for (int i = 0; i < c; ++i) active[s]->tickStereo (sl[i], sr[i]);

            if (diMode > 0)
            {
                for (int i = 0; i < c; ++i)
                {
                    const float d = di[i] * diLevel;
                    if (split) { const float mixed = 0.5f * (sl[i] + sr[i]); sl[i] = d; sr[i] = mixed; }
                    else { sl[i] = sl[i] * (1.f - diBlend) + d * diBlend; sr[i] = sr[i] * (1.f - diBlend) + d * diBlend; }
                }
            }
        }

        for (int i = 0; i < c; ++i) { const float g = outSm.getNextValue(); sl[i] *= g; sr[i] *= g; }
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
