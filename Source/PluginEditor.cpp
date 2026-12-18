#include "PluginEditor.h"

namespace
{
const juce::Colour amber { 0xffe8a33d }, cream { 0xfff2e6c9 }, panelBg { 0xff1b140e };

void styleLabel (juce::Label& l, const juce::String& text, float size = 13.0f, bool bold = true,
                 juce::Justification j = juce::Justification::centred)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (j);
    l.setColour (juce::Label::textColourId, cream);
    l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}
}

namespace ui
{
void Knob::init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text,
                 juce::Slider::SliderStyle style, int textBoxW)
{
    slider.setSliderStyle (style);
    if (style != juce::Slider::LinearBar)
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxW, 18);
    slider.setColour (juce::Slider::rotarySliderFillColourId, amber);
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3128));
    slider.setColour (juce::Slider::thumbColourId, cream);
    slider.setColour (juce::Slider::trackColourId, amber.withAlpha (0.7f));
    slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2e251c));
    slider.setColour (juce::Slider::textBoxTextColourId, cream);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    parent.addAndMakeVisible (slider);
    styleLabel (label, text, style == juce::Slider::LinearBar ? 11.0f : 13.0f);
    parent.addAndMakeVisible (label);
    att = std::make_unique<APVTS::SliderAttachment> (state, id, slider);
}

void Toggle::init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::String& text)
{
    button.setButtonText (text);
    button.setColour (juce::ToggleButton::textColourId, cream);
    button.setColour (juce::ToggleButton::tickColourId, amber);
    parent.addAndMakeVisible (button);
    att = std::make_unique<APVTS::ButtonAttachment> (state, id, button);
}

void Combo::init (juce::Component& parent, APVTS& state, const juce::String& id, const juce::StringArray& items)
{
    box.addItemList (items, 1);
    parent.addAndMakeVisible (box);
    att = std::make_unique<APVTS::ComboBoxAttachment> (state, id, box);
}

//==============================================================================
AmpPanel::AmpPanel (APVTS& s)
{
    juce::StringArray names;
    for (int i = 0; i < tube::kNumAmps; ++i) names.add (tube::ampModel (i).name);
    amp.init (*this, s, "amp", names);
    styleLabel (ampLabel, "AMP MODEL", 12.0f, true, juce::Justification::centredRight);
    addAndMakeVisible (ampLabel);
    bright.init (*this, s, "bright", "Bright");
    shape.init (*this, s, "shape", "Shape");

    const char* ids[]   = { "input", "gain", "bass", "mid", "treble", "presence", "power", "sag", "output" };
    const char* texts[] = { "INPUT", "GAIN", "BASS", "MID", "TREBLE", "PRESENCE", "POWER", "SAG", "OUTPUT" };
    for (size_t i = 0; i < knobs.size(); ++i)
        knobs[i].init (*this, s, ids[i], texts[i], juce::Slider::RotaryVerticalDrag);

    const char* bands[] = { "80", "250", "800", "2.5k", "6k" };
    for (size_t i = 0; i < geq.size(); ++i)
        geq[i].init (*this, s, "geq" + juce::String ((int) i + 1), bands[i], juce::Slider::LinearVertical, 50);
    styleLabel (geqLabel, "5-BAND GRAPHIC EQ", 12.0f, true, juce::Justification::centredLeft);
    addAndMakeVisible (geqLabel);
}

void AmpPanel::resized()
{
    auto area = getLocalBounds().reduced (14, 8);
    auto top = area.removeFromTop (30);
    ampLabel.setBounds (top.removeFromLeft (100));
    amp.box.setBounds (top.removeFromLeft (290).reduced (4, 2));
    top.removeFromLeft (20);
    bright.button.setBounds (top.removeFromLeft (90));
    shape.button.setBounds (top.removeFromLeft (90));

    area.removeFromTop (8);
    auto row = area.removeFromTop (170);
    const int w = row.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
    {
        auto col = row.removeFromLeft (w);
        k.label.setBounds (col.removeFromTop (22));
        k.slider.setBounds (col);
    }

    area.removeFromTop (6);
    geqLabel.setBounds (area.removeFromTop (22));
    auto g = area.removeFromLeft (420);
    const int gw = g.getWidth() / (int) geq.size();
    for (auto& k : geq)
    {
        auto col = g.removeFromLeft (gw);
        k.label.setBounds (col.removeFromBottom (18));
        k.slider.setBounds (col);
    }
}

//==============================================================================
PedalPanel::PedalPanel (APVTS& s)
{
    juce::StringArray names;
    for (int i = 0; i < tube::kNumFx; ++i) names.add (tube::fxInfo (i).name);

    for (int i = 0; i < kNumSlots; ++i)
    {
        auto& r = rows[(size_t) i];
        const juce::String id = "s" + juce::String (i + 1);
        styleLabel (r.name, (i < 4 ? "PRE " : "POST ") + juce::String (i < 4 ? i + 1 : i - 3), 12.0f, true,
                    juce::Justification::centredLeft);
        addAndMakeVisible (r.name);
        r.on.init (*this, s, id + "on", "On");
        r.type.init (*this, s, id + "type", names);
        for (int k = 0; k < 3; ++k)
            r.k[(size_t) k].init (*this, s, id + "p" + juce::String (k + 1), "", juce::Slider::LinearBar);
        r.type.box.onChange = [this, i] { refreshLabels (i); };
        refreshLabels (i);
    }
}

void PedalPanel::refreshLabels (int slot)
{
    auto& r = rows[(size_t) slot];
    const auto& info = tube::fxInfo (r.type.box.getSelectedItemIndex());
    const char* texts[3] = { info.l1, info.l2, info.l3 };
    const bool empty = r.type.box.getSelectedItemIndex() <= 0;
    for (size_t k = 0; k < 3; ++k)
    {
        r.k[k].label.setText (texts[k], juce::dontSendNotification);
        r.k[k].slider.setEnabled (! empty);
        r.k[k].slider.setVisible (! empty);
    }
}

void PedalPanel::paint (juce::Graphics& g)
{
    g.setColour (amber.withAlpha (0.35f));
    const int y = 14 + 4 * 52 + 14;
    g.drawLine (14.0f, (float) y, (float) getWidth() - 14.0f, (float) y, 1.0f);
    g.setColour (cream.withAlpha (0.6f));
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("AMP + CABINET", 0, y - 7, getWidth(), 14, juce::Justification::centred);
}

void PedalPanel::resized()
{
    auto area = getLocalBounds().reduced (14, 6);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        if (i == 4) area.removeFromTop (28);
        auto row = area.removeFromTop (52).reduced (0, 3);
        auto& r = rows[i];
        r.name.setBounds (row.removeFromLeft (60));
        r.on.button.setBounds (row.removeFromLeft (52));
        r.type.box.setBounds (row.removeFromLeft (210).reduced (0, 8));
        row.removeFromLeft (10);
        const int w = row.getWidth() / 3;
        for (auto& k : r.k)
        {
            auto col = row.removeFromLeft (w).reduced (6, 0);
            k.label.setBounds (col.removeFromTop (16));
            k.slider.setBounds (col.reduced (0, 2));
        }
    }
}

//==============================================================================
CabPanel::CabPanel (APVTS& s)
{
    juce::StringArray cabs, mics;
    for (int i = 0; i < tube::kNumCabs; ++i) cabs.add (tube::cabModel (i).name);
    for (int i = 0; i < tube::kNumMics; ++i) mics.add (tube::micModel (i).name);
    cabOn.init (*this, s, "cab", "Cabinet simulation on");
    cab.init (*this, s, "cabtype", cabs);
    mic.init (*this, s, "mictype", mics);
    pos.init (*this, s, "micpos", "MIC POSITION", juce::Slider::RotaryVerticalDrag);
    dist.init (*this, s, "micdist", "MIC DISTANCE", juce::Slider::RotaryVerticalDrag);
    styleLabel (cabLabel, "CABINET", 12.0f, true, juce::Justification::centredRight);
    styleLabel (micLabel, "MICROPHONE", 12.0f, true, juce::Justification::centredRight);
    styleLabel (note, "Position: 0 = cone centre (bright) ... 10 = cone edge (dark).   Distance: 0 = close (more bass) ... 10 = far.",
                12.0f, false, juce::Justification::centredLeft);
    addAndMakeVisible (cabLabel); addAndMakeVisible (micLabel); addAndMakeVisible (note);
}

void CabPanel::resized()
{
    auto area = getLocalBounds().reduced (20, 14);
    cabOn.button.setBounds (area.removeFromTop (28).removeFromLeft (260));
    area.removeFromTop (8);
    auto r1 = area.removeFromTop (30);
    cabLabel.setBounds (r1.removeFromLeft (110)); cab.box.setBounds (r1.removeFromLeft (320).reduced (4, 2));
    area.removeFromTop (6);
    auto r2 = area.removeFromTop (30);
    micLabel.setBounds (r2.removeFromLeft (110)); mic.box.setBounds (r2.removeFromLeft (320).reduced (4, 2));
    area.removeFromTop (14);
    auto r3 = area.removeFromTop (170).removeFromLeft (400);
    for (auto* k : { &pos, &dist })
    {
        auto col = r3.removeFromLeft (200);
        k->label.setBounds (col.removeFromTop (22));
        k->slider.setBounds (col);
    }
    note.setBounds (area.removeFromTop (24));
}
} // namespace ui

//==============================================================================
TubeStackEditor::TubeStackEditor (TubeStackProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      ampPanel (p.apvts), pedalPanel (p.apvts), cabPanel (p.apvts)
{
    tabs.setTabBarDepth (32);
    tabs.setColour (juce::TabbedComponent::backgroundColourId, juce::Colours::transparentBlack);
    tabs.setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
    tabs.addTab ("AMP",      panelBg, &ampPanel,   false);
    tabs.addTab ("PEDALS",   panelBg, &pedalPanel, false);
    tabs.addTab ("CAB & MIC", panelBg, &cabPanel,  false);
    addAndMakeVisible (tabs);

    inputBox.init (*this, p.apvts, "inch", { "Left", "Right", "Left + Right" });
    styleLabel (inputLabel, "INPUT CH", 12.0f, true, juce::Justification::centredRight);
    addAndMakeVisible (inputLabel);

    setSize (940, 600);
}

void TubeStackEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2118), 0, 0,
                                             juce::Colour (0xff120d09), 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (amber);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("TUBESTACK", 20, 8, 250, 34, juce::Justification::centredLeft);
    g.setColour (cream.withAlpha (0.5f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("amp  |  pedalboard  |  cab & mic   -   guitar & bass", 22, 40, 400, 16, juce::Justification::centredLeft);
}

void TubeStackEditor::resized()
{
    auto top = getLocalBounds().removeFromTop (60).reduced (16, 14);
    inputBox.box.setBounds (top.removeFromRight (130).reduced (0, 2));
    inputLabel.setBounds (top.removeFromRight (80));
    tabs.setBounds (getLocalBounds().withTrimmedTop (62).reduced (8, 4));
}
