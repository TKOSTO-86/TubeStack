#include "PluginEditor.h"

namespace
{
const juce::Colour kAmber { 0xffe8a33d }, kCream { 0xfff2e6c9 };

juce::Colour colourOf (uint32_t argb) { return juce::Colour (argb); }

void styleLabel (juce::Label& l, const juce::String& text, juce::Colour col, float size = 12.0f,
                 juce::Justification j = juce::Justification::centred, bool bold = true)
{
    l.setText (text, juce::dontSendNotification);
    l.setJustificationType (j);
    l.setColour (juce::Label::textColourId, col);
    l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

float paramValue (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    if (auto* p = s.getRawParameterValue (id)) return p->load();
    return 0.0f;
}
}

namespace ui
{
void Knob::init (juce::Component& parent, APVTS& st, const juce::String& id, const juce::String& text,
                 juce::Slider::SliderStyle style, juce::Colour accent, juce::Colour textCol, int textBoxW)
{
    slider.setSliderStyle (style);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textBoxW, 16);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0x66000000));
    slider.setColour (juce::Slider::thumbColourId, textCol);
    slider.setColour (juce::Slider::trackColourId, accent);
    slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0x55000000));
    slider.setColour (juce::Slider::textBoxTextColourId, textCol);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    parent.addAndMakeVisible (slider);
    styleLabel (label, text, textCol, 11.0f);
    parent.addAndMakeVisible (label);
    att = std::make_unique<APVTS::SliderAttachment> (st, id, slider);
}

void Toggle::init (juce::Component& parent, APVTS& st, const juce::String& id, const juce::String& text,
                   juce::Colour accent, juce::Colour textCol)
{
    button.setButtonText (text);
    button.setColour (juce::ToggleButton::textColourId, textCol);
    button.setColour (juce::ToggleButton::tickColourId, accent);
    parent.addAndMakeVisible (button);
    att = std::make_unique<APVTS::ButtonAttachment> (st, id, button);
}

void Combo::init (juce::Component& parent, APVTS& st, const juce::String& id, const juce::StringArray& itemsIn)
{
    box.addItemList (itemsIn, 1);
    parent.addAndMakeVisible (box);
    att = std::make_unique<APVTS::ComboBoxAttachment> (st, id, box);
}

//==============================================================================
AmpPanel::AmpPanel (APVTS& s) : state (s)
{
    juce::StringArray names;
    for (int i = 0; i < tube::kNumAmps; ++i) names.add (tube::ampSpec (i).name);
    amp.init (*this, s, "amp", names);
    amp.box.onChange = [this] { rebuild(); };
    addAndMakeVisible (brand);
    rebuild();
}

void AmpPanel::rebuild()
{
    items.clear();
    model = std::clamp (amp.box.getSelectedItemIndex(), 0, tube::kNumAmps - 1);
    const auto& spec = tube::ampSpec (model);
    const auto accent = colourOf (spec.accent), text = colourOf (spec.text);
    styleLabel (brand, spec.brand, text.withAlpha (0.7f), 12.0f, juce::Justification::centredLeft);

    for (const auto& c : spec.controls)
    {
        auto it = std::make_unique<Item>();
        it->spec = c;
        switch (c.kind)
        {
            case tube::CtlKind::Knob:
                it->knob = std::make_unique<Knob>();
                it->knob->init (*this, state, c.id, c.label, juce::Slider::RotaryVerticalDrag, accent, text);
                break;
            case tube::CtlKind::Slider:
                it->knob = std::make_unique<Knob>();
                it->knob->init (*this, state, c.id, c.label, juce::Slider::LinearVertical, accent, text, 44);
                if (c.freqId[0] != 0)
                {
                    it->freq = std::make_unique<Knob>();
                    it->freq->init (*this, state, c.freqId, "FREQ", juce::Slider::RotaryVerticalDrag, accent, text, 44);
                }
                break;
            case tube::CtlKind::Switch:
                it->sw = std::make_unique<Toggle>();
                it->sw->init (*this, state, c.id, c.label, accent, text);
                break;
            case tube::CtlKind::Select:
            {
                it->sel = std::make_unique<Combo>();
                it->sel->init (*this, state, c.id, juce::StringArray::fromTokens (c.items, "|", ""));
                it->caption = std::make_unique<juce::Label>();
                styleLabel (*it->caption, c.label, text, 11.0f);
                addAndMakeVisible (*it->caption);
                break;
            }
        }
        items.push_back (std::move (it));
    }
    resized();
    repaint();
}

void AmpPanel::paint (juce::Graphics& g)
{
    const auto& spec = tube::ampSpec (model);
    auto r = getLocalBounds().toFloat();
    g.setColour (colourOf (spec.bg)); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (colourOf (spec.panel)); g.fillRoundedRectangle (r.reduced (6.0f), 6.0f);
    g.setColour (colourOf (spec.accent).withAlpha (0.8f));
    g.fillRect (r.reduced (6.0f).removeFromTop (3.0f));
}

void AmpPanel::resized()
{
    auto area = getLocalBounds().reduced (18, 14);
    auto head = area.removeFromTop (30);
    amp.box.setBounds (head.removeFromLeft (300).reduced (0, 2));
    head.removeFromLeft (14);
    brand.setBounds (head);
    area.removeFromTop (6);

    std::vector<Item*> knobs, sliders, switches, selects;
    for (auto& it : items)
    {
        switch (it->spec.kind)
        {
            case tube::CtlKind::Knob:   knobs.push_back (it.get()); break;
            case tube::CtlKind::Slider: sliders.push_back (it.get()); break;
            case tube::CtlKind::Switch: switches.push_back (it.get()); break;
            case tube::CtlKind::Select: selects.push_back (it.get()); break;
        }
    }

    // knobs: up to 8 per row
    const int perRow = 8;
    const int rows = knobs.empty() ? 0 : ((int) knobs.size() + perRow - 1) / perRow;
    const int knobH = sliders.empty() ? 170 : 130;
    for (int r = 0; r < rows; ++r)
    {
        auto row = area.removeFromTop (knobH);
        const int inRow = std::min (perRow, (int) knobs.size() - r * perRow);
        const int w = std::min (row.getWidth() / std::max (inRow, 1), 130);
        for (int i = 0; i < inRow; ++i)
        {
            auto col = row.removeFromLeft (w);
            auto* k = knobs[(size_t) (r * perRow + i)];
            k->knob->label.setBounds (col.removeFromTop (22));
            k->knob->slider.setBounds (col);
        }
    }

    // switches + selectors on one strip
    auto strip = area.removeFromTop (38).reduced (0, 4);
    for (auto* s : selects)
    {
        s->caption->setBounds (strip.removeFromLeft (80));
        s->sel->box.setBounds (strip.removeFromLeft (130).reduced (0, 1));
        strip.removeFromLeft (14);
    }
    for (auto* s : switches) { s->sw->button.setBounds (strip.removeFromLeft (124)); }

    // sliders along the bottom
    if (! sliders.empty())
    {
        area.removeFromTop (4);
        const int w = std::min (area.getWidth() / (int) sliders.size(), 92);
        for (auto* s : sliders)
        {
            auto col = area.removeFromLeft (w);
            if (s->freq) { s->freq->label.setBounds (col.removeFromTop (14)); s->freq->slider.setBounds (col.removeFromTop (64)); }
            s->knob->label.setBounds (col.removeFromBottom (16));
            s->knob->slider.setBounds (col);
        }
    }
}

//==============================================================================
PedalPanel::PedalPanel (APVTS& s, int slotIndex) : slot (slotIndex)
{
    juce::StringArray names;
    for (int i = 0; i < tube::kNumFx; ++i) names.add (tube::fxInfo (i).name);
    const juce::String id = "s" + juce::String (slot + 1);
    type.init (*this, s, id + "type", names);
    on.init (*this, s, id + "on", "ON", kAmber, kCream);
    for (int k = 0; k < tube::kMaxKnobs; ++k)
        knobs[(size_t) k].init (*this, s, id + "p" + juce::String (k + 1), "", juce::Slider::RotaryVerticalDrag,
                                kAmber, juce::Colour (0xfff5f5f5), 52);
    type.box.onChange = [this] { refresh(); };
    styleLabel (title, slot < 4 ? "PEDAL " + juce::String (slot + 1) + "  -  BEFORE AMP" : "EFFECT " + juce::String (slot - 3) + "  -  AFTER CAB",
                kCream.withAlpha (0.7f), 12.0f, juce::Justification::centredLeft);
    addAndMakeVisible (title);
    refresh();
}

void PedalPanel::refresh()
{
    const auto& info = tube::fxInfo (type.box.getSelectedItemIndex());
    for (int k = 0; k < tube::kMaxKnobs; ++k)
    {
        auto& kn = knobs[(size_t) k];
        const bool used = k < info.knobs;
        kn.slider.setVisible (used); kn.label.setVisible (used);
        if (used) kn.label.setText (info.labels[k], juce::dontSendNotification);
    }
    resized(); repaint();
}

void PedalPanel::paint (juce::Graphics& g)
{
    const auto& info = tube::fxInfo (type.box.getSelectedItemIndex());
    g.setColour (juce::Colour (0xff17120d)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    auto body = getLocalBounds().toFloat().reduced (60.0f, 54.0f);
    body.setHeight (body.getHeight() - 8.0f);
    const auto col = colourOf (info.color);
    g.setGradientFill (juce::ColourGradient (col.brighter (0.15f), body.getX(), body.getY(), col.darker (0.35f), body.getX(), body.getBottom(), false));
    g.fillRoundedRectangle (body, 14.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (body, 14.0f, 2.0f);
    // footswitch + LED
    g.setColour (juce::Colour (0xffc7c7c7)); g.fillEllipse (body.getCentreX() - 22, body.getBottom() - 56, 44, 44);
    g.setColour (juce::Colour (0xff6a6a6a)); g.drawEllipse (body.getCentreX() - 22, body.getBottom() - 56, 44, 44, 3.0f);
    g.setColour (on.button.getToggleState() && info.knobs > 0 ? juce::Colour (0xffff3030) : juce::Colour (0xff501010));
    g.fillEllipse (body.getCentreX() - 6, body.getY() + 12, 12, 12);
    const bool light = col.getPerceivedBrightness() > 0.6f;
    g.setColour (light ? juce::Colours::black : juce::Colours::white);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText (info.name, body.withTrimmedTop (28.0f).withHeight (28.0f).toNearestInt(), juce::Justification::centred);
}

void PedalPanel::resized()
{
    auto area = getLocalBounds().reduced (16, 10);
    auto top = area.removeFromTop (30);
    title.setBounds (top.removeFromLeft (230));
    type.box.setBounds (top.removeFromLeft (330).reduced (0, 2));
    top.removeFromLeft (10);
    on.button.setBounds (top.removeFromLeft (80));

    auto body = getLocalBounds().reduced (60, 54);
    body.removeFromTop (62); body.removeFromBottom (70);
    const int n = tube::fxInfo (type.box.getSelectedItemIndex()).knobs;
    if (n == 0) return;
    const int perRow = n > 4 ? (n + 1) / 2 : n, rows = n > 4 ? 2 : 1;
    const int rowH = body.getHeight() / rows;
    for (int r = 0; r < rows; ++r)
    {
        auto row = body.removeFromTop (rowH);
        const int inRow = std::min (perRow, n - r * perRow);
        const int w = std::min (row.getWidth() / std::max (inRow, 1), 120);
        row.reduce ((row.getWidth() - w * inRow) / 2, 0);
        for (int i = 0; i < inRow; ++i)
        {
            auto col = row.removeFromLeft (w);
            auto& k = knobs[(size_t) (r * perRow + i)];
            k.label.setBounds (col.removeFromTop (18));
            k.slider.setBounds (col);
        }
    }
}

//==============================================================================
CabPanel::CabPanel (APVTS& s)
{
    juce::StringArray cabs, mics, rooms;
    for (int i = 0; i < tube::kNumCabs; ++i) cabs.add (tube::cabModel (i).name);
    for (int i = 0; i < tube::kNumMics; ++i) mics.add (tube::micModel (i).name);
    for (int i = 0; i < tube::RoomMic::kNumRooms; ++i) rooms.add (tube::RoomMic::roomName (i));
    const auto text = kCream;
    cabOn.init (*this, s, "cab", "CABINET ON", kAmber, text);
    cab.init (*this, s, "cabtype", cabs);
    mic.init (*this, s, "mictype", mics);
    roomType.init (*this, s, "roomtype", rooms);
    pos.init (*this, s, "micpos", "MIC POSITION", juce::Slider::RotaryVerticalDrag, kAmber, text);
    dist.init (*this, s, "micdist", "MIC DISTANCE", juce::Slider::RotaryVerticalDrag, kAmber, text);
    tweeter.init (*this, s, "tweeter", "TWEETER", juce::Slider::RotaryVerticalDrag, kAmber, text);
    roomLevel.init (*this, s, "roomlevel", "ROOM LEVEL", juce::Slider::RotaryVerticalDrag, kAmber, text);
    roomDist.init (*this, s, "roomdist", "ROOM DISTANCE", juce::Slider::RotaryVerticalDrag, kAmber, text);
    roomTone.init (*this, s, "roomtone", "ROOM TONE", juce::Slider::RotaryVerticalDrag, kAmber, text);
    styleLabel (cabLabel, "CABINET", text, 12.0f, juce::Justification::centredRight);
    styleLabel (micLabel, "MICROPHONE", text, 12.0f, juce::Justification::centredRight);
    styleLabel (roomLabel, "ROOM / AMBIENCE MIC", kAmber, 12.0f, juce::Justification::centredLeft);
    styleLabel (roomTypeLabel, "ROOM", text, 12.0f, juce::Justification::centredRight);
    for (auto* l : { &cabLabel, &micLabel, &roomLabel, &roomTypeLabel }) addAndMakeVisible (l);
}

void CabPanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff17120d)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (kAmber.withAlpha (0.35f));
    g.drawLine (20.0f, 250.0f, (float) getWidth() - 20.0f, 250.0f, 1.0f);
}

void CabPanel::resized()
{
    auto area = getLocalBounds().reduced (20, 12);
    auto r0 = area.removeFromTop (28);
    cabOn.button.setBounds (r0.removeFromLeft (200));
    auto r1 = area.removeFromTop (30);
    cabLabel.setBounds (r1.removeFromLeft (110)); cab.box.setBounds (r1.removeFromLeft (330).reduced (4, 2));
    auto r2 = area.removeFromTop (30);
    micLabel.setBounds (r2.removeFromLeft (110)); mic.box.setBounds (r2.removeFromLeft (330).reduced (4, 2));
    area.removeFromTop (6);
    auto knobs = area.removeFromTop (150);
    for (auto* k : { &pos, &dist, &tweeter })
    {
        auto col = knobs.removeFromLeft (130);
        k->label.setBounds (col.removeFromTop (20)); k->slider.setBounds (col);
    }
    area.removeFromTop (22);
    auto r3 = area.removeFromTop (28);
    roomLabel.setBounds (r3.removeFromLeft (220));
    roomTypeLabel.setBounds (r3.removeFromLeft (60)); roomType.box.setBounds (r3.removeFromLeft (150).reduced (4, 2));
    auto rk = area.removeFromTop (150);
    for (auto* k : { &roomLevel, &roomDist, &roomTone })
    {
        auto col = rk.removeFromLeft (130);
        k->label.setBounds (col.removeFromTop (20)); k->slider.setBounds (col);
    }
}

//==============================================================================
InputPanel::InputPanel (APVTS& s, tube::Tuner& t) : state (s), tuner (t)
{
    tunerOn.init (*this, s, "tuner", "TUNER ON  (mutes output)", kAmber, kCream);
    inch.init (*this, s, "inch", { "Left", "Right", "Left + Right" });
    trim.init (*this, s, "input", "INPUT TRIM", juce::Slider::RotaryVerticalDrag, kAmber, kCream);
    ref.init (*this, s, "tuneref", "REFERENCE A4", juce::Slider::RotaryVerticalDrag, kAmber, kCream);
    styleLabel (inLabel, "INPUT CHANNEL", kCream, 12.0f, juce::Justification::centredRight);
    addAndMakeVisible (inLabel);
}

void InputPanel::timerCallback()
{
    const auto r = tuner.detect (paramValue (state, "tuneref"));
    if (r.valid) { result = r; holdFrames = 12; }
    else if (holdFrames > 0) --holdFrames;
    else result.valid = false;
    repaint();
}

void InputPanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff17120d)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    auto box = juce::Rectangle<float> (20.0f, 60.0f, 520.0f, 250.0f);
    g.setColour (juce::Colour (0xff0b0907)); g.fillRoundedRectangle (box, 10.0f);
    g.setColour (kAmber.withAlpha (0.5f)); g.drawRoundedRectangle (box, 10.0f, 1.5f);

    const bool on = paramValue (state, "tuner") > 0.5f;
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.setColour (on ? kAmber : kCream.withAlpha (0.4f));
    g.drawText (on ? "TUNER ACTIVE - OUTPUT MUTED" : "TUNER (switch on to mute the output while tuning)", box.removeFromTop (30.0f).toNearestInt(), juce::Justification::centred);

    if (result.valid)
    {
        const bool inTune = std::abs (result.cents) < 4.0f;
        g.setColour (inTune ? juce::Colour (0xff59d96a) : kCream);
        g.setFont (juce::FontOptions (84.0f, juce::Font::bold));
        g.drawText (juce::String (tube::Tuner::noteName (result.midi)), box.removeFromTop (110.0f).toNearestInt(), juce::Justification::centred);
        g.setFont (juce::FontOptions (16.0f));
        g.setColour (kCream.withAlpha (0.8f));
        g.drawText (juce::String (result.freq, 1) + " Hz     " + juce::String (result.cents, 1) + " cents", box.removeFromTop (24.0f).toNearestInt(), juce::Justification::centred);

        auto bar = box.reduced (30.0f, 10.0f).withHeight (36.0f);
        g.setColour (juce::Colour (0xff2a231b)); g.fillRoundedRectangle (bar, 6.0f);
        g.setColour (kCream.withAlpha (0.5f)); g.fillRect (bar.getCentreX() - 1.0f, bar.getY(), 2.0f, bar.getHeight());
        const float x = bar.getCentreX() + std::clamp (result.cents, -50.0f, 50.0f) / 50.0f * (bar.getWidth() * 0.5f - 8.0f);
        g.setColour (inTune ? juce::Colour (0xff59d96a) : kAmber);
        g.fillRoundedRectangle (x - 5.0f, bar.getY() + 3.0f, 10.0f, bar.getHeight() - 6.0f, 3.0f);
        g.setFont (juce::FontOptions (11.0f)); g.setColour (kCream.withAlpha (0.6f));
        g.drawText ("flat", bar.toNearestInt().withTrimmedRight (bar.getWidth() - 40), juce::Justification::centredLeft);
        g.drawText ("sharp", bar.toNearestInt().withTrimmedLeft (bar.getWidth() - 40), juce::Justification::centredRight);
    }
    else
    {
        g.setColour (kCream.withAlpha (0.35f));
        g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
        g.drawText ("play a note", box.reduced (0, 40).toNearestInt(), juce::Justification::centred);
    }
}

void InputPanel::resized()
{
    auto area = getLocalBounds().reduced (20, 12);
    tunerOn.button.setBounds (area.removeFromTop (30).removeFromLeft (260));
    area.removeFromTop (290);
    auto r = area.removeFromTop (30);
    inLabel.setBounds (r.removeFromLeft (130)); inch.box.setBounds (r.removeFromLeft (150).reduced (4, 2));
    auto side = getLocalBounds().reduced (20, 20).removeFromRight (280);
    auto k1 = side.removeFromTop (150), k2 = side.removeFromTop (150);
    trim.label.setBounds (k1.removeFromTop (20)); trim.slider.setBounds (k1);
    ref.label.setBounds (k2.removeFromTop (20)); ref.slider.setBounds (k2);
}

//==============================================================================
OutputPanel::OutputPanel (APVTS& s)
{
    diMode.init (*this, s, "dimode", { "Off", "Pre-EQ (clean)", "Post-EQ (preamp)" });
    split.init (*this, s, "displit", "SPLIT: L = DI, R = AMP / CAB", kAmber, kCream);
    output.init (*this, s, "output", "OUTPUT", juce::Slider::RotaryVerticalDrag, kAmber, kCream);
    diLevel.init (*this, s, "dilevel", "DI LEVEL", juce::Slider::RotaryVerticalDrag, kAmber, kCream);
    diBlend.init (*this, s, "diblend", "DI / CAB BLEND", juce::Slider::RotaryVerticalDrag, kAmber, kCream);
    styleLabel (diLabel, "DI MODE", kCream, 12.0f, juce::Justification::centredRight);
    addAndMakeVisible (diLabel);
}

void OutputPanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff17120d)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (kCream.withAlpha (0.55f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawFittedText ("DI: Pre-EQ taps the clean signal after your pedals. Post-EQ taps the amp after its preamp, EQ and compressor, before the power stage. "
                      "Blend 0 = amp/cab only, 10 = DI only. Split mode sends the DI to the left channel and the amp/cab to the right, for recording both.",
                      juce::Rectangle<int> (20, getHeight() - 70, getWidth() - 40, 56), juce::Justification::topLeft, 3);
}

void OutputPanel::resized()
{
    auto area = getLocalBounds().reduced (20, 14);
    auto r = area.removeFromTop (30);
    diLabel.setBounds (r.removeFromLeft (100)); diMode.box.setBounds (r.removeFromLeft (200).reduced (4, 2));
    r.removeFromLeft (20); split.button.setBounds (r.removeFromLeft (300));
    area.removeFromTop (10);
    auto knobs = area.removeFromTop (170);
    for (auto* k : { &output, &diLevel, &diBlend })
    {
        auto col = knobs.removeFromLeft (150);
        k->label.setBounds (col.removeFromTop (20)); k->slider.setBounds (col);
    }
}

//==============================================================================
ChainStrip::ChainStrip (APVTS& s) : state (s) { startTimerHz (10); }

juce::Rectangle<float> ChainStrip::tileBounds (int i) const
{
    const float gap = 14.0f, w = ((float) getWidth() - gap * (kTiles + 1)) / (float) kTiles;
    return { gap + (float) i * (w + gap), 8.0f, w, (float) getHeight() - 16.0f };
}

void ChainStrip::paint (juce::Graphics& g)
{
    for (int i = 0; i < kTiles; ++i)
    {
        const auto r = tileBounds (i);
        if (i < kTiles - 1)
        {
            const float y = r.getCentreY();
            g.setColour (kCream.withAlpha (0.35f));
            g.drawLine (r.getRight(), y, r.getRight() + 14.0f, y, 2.0f);
        }
        juce::String name; juce::Colour col (0xff2c2620); bool power = false, hasLed = false, lit = false;
        const int slot = slotOfTile (i);
        if (slot >= 0)
        {
            const int type = (int) paramValue (state, "s" + juce::String (slot + 1) + "type");
            const auto& info = tube::fxInfo (type);
            name = type == 0 ? "empty" : info.name; col = type == 0 ? juce::Colour (0xff25201a) : colourOf (info.color);
            hasLed = type > 0; lit = paramValue (state, "s" + juce::String (slot + 1) + "on") > 0.5f; power = hasLed;
        }
        else if (i == 0) { name = paramValue (state, "tuner") > 0.5f ? "TUNER ON" : "INPUT / TUNER"; col = juce::Colour (0xff3a3128); }
        else if (i == 5) { name = tube::ampSpec ((int) paramValue (state, "amp")).name; col = colourOf (tube::ampSpec ((int) paramValue (state, "amp")).accent).darker (0.5f); }
        else if (i == 6) { name = paramValue (state, "cab") > 0.5f ? "CAB & MIC" : "CAB (off)"; col = juce::Colour (0xff4a3b2a); }
        else { name = "OUTPUT / DI"; col = juce::Colour (0xff3a3128); }

        g.setColour (col.withMultipliedBrightness (power && ! lit ? 0.5f : 1.0f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (i == selected ? kAmber : juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (1.0f), 8.0f, i == selected ? 3.0f : 1.5f);
        const bool light = col.getPerceivedBrightness() > 0.62f;
        g.setColour (light ? juce::Colours::black : juce::Colours::white);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawFittedText (name, r.reduced (6.0f, 18.0f).toNearestInt(), juce::Justification::centred, 3, 0.8f);
        if (hasLed)
        {
            g.setColour (lit ? juce::Colour (0xffff3030) : juce::Colour (0xff501010));
            g.fillEllipse (r.getX() + 7.0f, r.getY() + 7.0f, 10.0f, 10.0f);
        }
        g.setColour ((light ? juce::Colours::black : juce::Colours::white).withAlpha (0.5f));
        g.setFont (juce::FontOptions (9.5f));
        g.drawText (i == 0 ? "IN" : i == 5 ? "AMP" : i == 6 ? "CAB" : i == 11 ? "OUT" : (slot < 4 ? "PRE" : "POST"),
                    r.toNearestInt().withTrimmedLeft (22).removeFromTop (18), juce::Justification::centredLeft);
    }
}

void ChainStrip::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < kTiles; ++i)
    {
        const auto r = tileBounds (i);
        if (! r.contains (e.position)) continue;
        const int slot = slotOfTile (i);
        if (slot >= 0 && juce::Rectangle<float> (r.getX(), r.getY(), 24.0f, 24.0f).contains (e.position))
        {
            if (auto* p = state.getParameter ("s" + juce::String (slot + 1) + "on"))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
                p->endChangeGesture();
            }
            return;
        }
        selected = i;
        if (onSelect) onSelect (i);
        repaint();
        return;
    }
}
} // namespace ui

//==============================================================================
TubeStackEditor::TubeStackEditor (TubeStackProcessor& p)
    : AudioProcessorEditor (&p), proc (p), strip (p.apvts), inputPanel (p.apvts, p.tuner),
      ampPanel (p.apvts), cabPanel (p.apvts), outPanel (p.apvts)
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        pedals[(size_t) s] = std::make_unique<ui::PedalPanel> (p.apvts, s);
        addChildComponent (*pedals[(size_t) s]);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &inputPanel, &ampPanel, &cabPanel, &outPanel })
        addChildComponent (c);
    addAndMakeVisible (strip);
    strip.onSelect = [this] (int tile) { select (tile); };
    setSize (1100, 680);
    select (5);
}

void TubeStackEditor::select (int tile)
{
    if (current) current->setVisible (false);
    switch (tile)
    {
        case 0:  current = &inputPanel; break;
        case 5:  current = &ampPanel; break;
        case 6:  current = &cabPanel; break;
        case 11: current = &outPanel; break;
        default: current = pedals[(size_t) (tile >= 1 && tile <= 4 ? tile - 1 : tile - 3)].get(); break;
    }
    strip.selected = tile;
    current->setVisible (true);
    resized();
}

void TubeStackEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2118), 0, 0, juce::Colour (0xff120d09), 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (kAmber);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("TUBESTACK BASS", 20, 8, 300, 30, juce::Justification::centredLeft);
    g.setColour (kCream.withAlpha (0.5f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("click a block to edit it   |   click the red LED on a pedal to switch it on / off", 20, 36, 600, 16, juce::Justification::centredLeft);
}

void TubeStackEditor::resized()
{
    auto area = getLocalBounds();
    area.removeFromTop (58);
    strip.setBounds (area.removeFromTop (96));
    area.reduce (10, 6);
    for (auto* c : std::initializer_list<juce::Component*> { &inputPanel, &ampPanel, &cabPanel, &outPanel })
        c->setBounds (area);
    for (auto& p : pedals) p->setBounds (area);
}
