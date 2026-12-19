#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Amp.h"
#include "Cab.h"
#include "Room.h"
#include "Effects.h"
#include "Tuner.h"

constexpr int kNumSlots = 8;      // slots 0-3: pedals before the amp, slots 4-7: effects after the cab

class TubeStackProcessor : public juce::AudioProcessor
{
public:
    TubeStackProcessor();
    ~TubeStackProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    tube::Tuner tuner;

private:
    float get (std::atomic<float>* p) const { return p->load(); }

    tube::Amp amp;
    tube::CabSim cab;
    tube::RoomMic room;
    std::array<std::array<std::unique_ptr<tube::Fx>, tube::kNumFx>, kNumSlots> fx;
    std::array<int, kNumSlots> lastType {};
    tube::DelayLine diPreDelay, diPostDelay;
    juce::SmoothedValue<float> outSm;

    juce::AudioBuffer<float> monoBuf, diBuf, stereoBuf;
    int maxBlock = 512, ampLatency = 0, postLatency = 0;
    double sampleRate = 48000.0;

    std::atomic<float> *pInput, *pOutput, *pInCh, *pAmp, *pSel, *pTuner, *pTuneRef,
                       *pDiMode, *pDiLevel, *pDiBlend, *pDiSplit,
                       *pCabOn, *pCab, *pMic, *pMicPos, *pMicDist, *pTweeter,
                       *pRoomLevel, *pRoomType, *pRoomDist, *pRoomTone;
    std::atomic<float> *pK[10], *pF[5], *pS[10], *pW[6];
    std::atomic<float> *pType[kNumSlots], *pOn[kNumSlots], *pKnob[kNumSlots][tube::kMaxKnobs];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TubeStackProcessor)
};
