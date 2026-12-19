#pragma once
#include "PluginProcessor.h"

namespace ui
{
using APVTS = juce::AudioProcessorValueTreeState;

struct Knob
{
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> att;     // declared last -> destroyed first
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text,
               juce::Slider::SliderStyle style, juce::Colour accent, juce::Colour textCol, int textBoxW = 60);
};

struct Toggle
{
    juce::ToggleButton button;
    std::unique_ptr<APVTS::ButtonAttachment> att;
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text,
               juce::Colour accent, juce::Colour textCol);
};

struct Combo
{
    juce::ComboBox box;
    std::unique_ptr<APVTS::ComboBoxAttachment> att;
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::StringArray& items);
};

/** Amp front panel: rebuilt from the selected model's ControlSpec list. */
class AmpPanel : public juce::Component
{
public:
    explicit AmpPanel (APVTS&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void rebuild();
    struct Item
    {
        tube::ControlSpec spec;
        std::unique_ptr<Knob> knob, freq;
        std::unique_ptr<Toggle> sw;
        std::unique_ptr<Combo> sel;
        std::unique_ptr<juce::Label> caption;
    };
    APVTS& state;
    Combo amp;
    juce::Label brand;
    std::vector<std::unique_ptr<Item>> items;
    int model = 0;
};

class PedalPanel : public juce::Component
{
public:
    PedalPanel (APVTS&, int slot);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void refresh();
    int slot;
    Combo type; Toggle on;
    std::array<Knob, tube::kMaxKnobs> knobs;
    juce::Label title;
};

class CabPanel : public juce::Component
{
public:
    explicit CabPanel (APVTS&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Toggle cabOn; Combo cab, mic, roomType;
    Knob pos, dist, tweeter, roomLevel, roomDist, roomTone;
    juce::Label cabLabel, micLabel, roomLabel, roomTypeLabel;
};

class InputPanel : public juce::Component, private juce::Timer
{
public:
    InputPanel (APVTS&, tube::Tuner&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (isVisible()) startTimerHz (25); else stopTimer(); }
private:
    void timerCallback() override;
    APVTS& state; tube::Tuner& tuner;
    Toggle tunerOn; Combo inch; Knob trim, ref;
    juce::Label inLabel;
    tube::Tuner::Result result; int holdFrames = 0;
};

class OutputPanel : public juce::Component
{
public:
    explicit OutputPanel (APVTS&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    Combo diMode; Toggle split; Knob output, diLevel, diBlend;
    juce::Label diLabel;
};

/** Darkglass-Ultimate-style signal chain: input - pedals - amp - cab - post effects - output. */
class ChainStrip : public juce::Component, private juce::Timer
{
public:
    static constexpr int kTiles = 12;      // 0 input, 1-4 pre pedals, 5 amp, 6 cab, 7-10 post, 11 output
    ChainStrip (APVTS&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;
    int selected = 5;
private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<float> tileBounds (int i) const;
    static int slotOfTile (int i) { return i >= 1 && i <= 4 ? i - 1 : (i >= 7 && i <= 10 ? i - 3 : -1); }
    APVTS& state;
};
} // namespace ui

class TubeStackEditor : public juce::AudioProcessorEditor
{
public:
    explicit TubeStackEditor (TubeStackProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void select (int tile);
    TubeStackProcessor& proc;
    ui::ChainStrip strip;
    ui::InputPanel inputPanel;
    std::array<std::unique_ptr<ui::PedalPanel>, kNumSlots> pedals;
    ui::AmpPanel ampPanel;
    ui::CabPanel cabPanel;
    ui::OutputPanel outPanel;
    juce::Component* current = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TubeStackEditor)
};
