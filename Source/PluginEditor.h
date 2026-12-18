#pragma once
#include "PluginProcessor.h"

namespace ui
{
using APVTS = juce::AudioProcessorValueTreeState;

struct Knob
{
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> att;
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text,
               juce::Slider::SliderStyle style, int textBoxW = 64);
};

struct Toggle
{
    juce::ToggleButton button;
    std::unique_ptr<APVTS::ButtonAttachment> att;
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text);
};

struct Combo
{
    juce::ComboBox box;
    std::unique_ptr<APVTS::ComboBoxAttachment> att;
    void init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::StringArray& items);
};

class AmpPanel : public juce::Component
{
public:
    explicit AmpPanel (APVTS&);
    void resized() override;
private:
    Combo amp; Toggle bright, shape;
    std::array<Knob, 9> knobs;
    std::array<Knob, 5> geq;
    juce::Label ampLabel, geqLabel;
};

class PedalPanel : public juce::Component
{
public:
    explicit PedalPanel (APVTS&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Row
    {
        juce::Label name;
        Toggle on; Combo type;
        std::array<Knob, 3> k;
    };
    void refreshLabels (int slot);
    std::array<Row, kNumSlots> rows;
};

class CabPanel : public juce::Component
{
public:
    explicit CabPanel (APVTS&);
    void resized() override;
private:
    Toggle cabOn; Combo cab, mic; Knob pos, dist;
    juce::Label cabLabel, micLabel, note;
};
} // namespace ui

class TubeStackEditor : public juce::AudioProcessorEditor
{
public:
    explicit TubeStackEditor (TubeStackProcessor&);
    ~TubeStackEditor() override { tabs.clearTabs(); }
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    TubeStackProcessor& proc;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    ui::AmpPanel ampPanel;
    ui::PedalPanel pedalPanel;
    ui::CabPanel cabPanel;
    ui::Combo inputBox;
    juce::Label inputLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TubeStackEditor)
};
