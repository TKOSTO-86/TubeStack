#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Amp.h"
#include "Cab.h"
#include "Effects.h"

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

private:
    float get (std::atomic<float>* p) const { return p->load(); }

    tube::Amp amp;
    tube::CabSim cab;
    std::array<std::array<std::unique_ptr<tube::Fx>, tube::kNumFx>, kNumSlots> fx;
    std::array<int, kNumSlots> lastType {};

    juce::AudioBuffer<float> monoBuf, stereoBuf;
    int maxBlock = 512;

    std::atomic<float> *pInput, *pGain, *pBass, *pMid, *pTreble, *pPresence, *pPower, *pSag, *pOutput,
                       *pAmp, *pBright, *pShape, *pInCh,
                       *pCabOn, *pCab, *pMic, *pMicPos, *pMicDist;
    std::atomic<float>* pGeq[5];
    std::atomic<float>* pType[kNumSlots];
    std::atomic<float>* pOn[kNumSlots];
    std::atomic<float>* pK[kNumSlots][3];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TubeStackProcessor)
};
