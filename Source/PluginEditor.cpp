#include "PluginEditor.h"

using namespace esx;

namespace
{
juce::Font mono (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h,
                                          bold ? juce::Font::bold : juce::Font::plain));
}
juce::Font sans (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}
void styleLabel (juce::Label& l, float h = 11.0f, juce::Justification j = juce::Justification::centredLeft)
{
    l.setFont (sans (h, true));
    l.setColour (juce::Label::textColourId, gui::dim);
    l.setJustificationType (j);
}
}

//==============================================================================
namespace gui
{
ESXLookAndFeel::ESXLookAndFeel()
{
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, orange);
    setColour (juce::TextButton::textColourOffId, textCol);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::textColourId, textCol);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, orange);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, textCol);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, orange);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
    setColour (juce::Slider::textBoxTextColourId, amber);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::thumbColourId, orange);
    setColour (juce::Slider::trackColourId, orange);
    setColour (juce::Slider::backgroundColourId, panelHi);
    setColour (juce::Label::textColourId, textCol);
}

void ESXLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                       float startAngle, float endAngle, juce::Slider& s)
{
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float d = juce::jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float r = d * 0.5f;

    g.setColour (juce::Colour (0xff0e0e10));
    g.fillEllipse (c.x - r, c.y - r, d, d);
    g.setColour (juce::Colour (0xff3a3a42));
    g.drawEllipse (c.x - r, c.y - r, d, d, 1.5f);

    const float arcR = r - 3.0f;
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff2b2b30));
    g.strokePath (track, juce::PathStrokeType (3.0f));

    const float ang = startAngle + pos * (endAngle - startAngle);
    juce::Path val;
    val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, ang, true);
    g.setColour (s.isEnabled() ? orange : dim);
    g.strokePath (val, juce::PathStrokeType (3.0f));

    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -r + 7.0f, 3.0f, r * 0.42f, 1.0f);
    g.setColour (juce::Colours::white);
    g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

//------------------------------------------------------------------------------
Knob::Knob (const juce::String& title, bool withMotion) : hasMotion (withMotion)
{
    titleLabel.setText (title, juce::dontSendNotification);
    styleLabel (titleLabel, 11.0f, juce::Justification::centred);
    addAndMakeVisible (titleLabel);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 15);
    addAndMakeVisible (slider);
    if (hasMotion)
    {
        motionBtn.setClickingTogglesState (false);
        motionBtn.setTooltip ("Motion sequence active - click to clear it for this pattern");
        addAndMakeVisible (motionBtn);
    }
}

void Knob::attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    att.reset();
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    titleLabel.setBounds (r.removeFromTop (14));
    slider.setBounds (r);
    if (hasMotion) motionBtn.setBounds (getWidth() - 20, 14, 18, 15);
}

//------------------------------------------------------------------------------
PadGrid::PadGrid (ESXProcessor& p, int& selPart, std::function<void (int)> onSelect)
    : proc (p), sel (selPart), select (std::move (onSelect)) {}

int PadGrid::partAt (juce::Point<int> pt) const
{
    const int cw = getWidth() / 4, ch = getHeight() / 4;
    const int cx = pt.x / juce::jmax (1, cw), cy = pt.y / juce::jmax (1, ch);
    if (cx < 0 || cx > 3 || cy < 0 || cy > 3) return -1;
    return cy * 4 + cx;
}

void PadGrid::paint (juce::Graphics& g)
{
    const float cw = (float) getWidth() / 4.0f, ch = (float) getHeight() / 4.0f;
    for (int p = 0; p < NumParts; ++p)
    {
        auto r = juce::Rectangle<float> ((float) (p % 4) * cw, (float) (p / 4) * ch, cw, ch).reduced (3.0f);
        const bool muted = proc.apvts.getRawParameterValue (pid (p, "mute"))->load() > 0.5f;
        const bool solo  = proc.apvts.getRawParameterValue (pid (p, "solo"))->load() > 0.5f;
        const float flash = proc.partFlash[p].load();

        auto col = partColour (p);
        g.setColour (muted ? panelHi : col.darker (0.55f).interpolatedWith (col, flash));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (p == sel ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 8.0f, p == sel ? 2.5f : 1.0f);

        g.setColour (muted ? dim : juce::Colours::black.withAlpha (0.85f));
        g.setFont (sans (11.0f, true));
        g.drawText (juce::String (p + 1), r.reduced (6.0f, 4.0f).removeFromTop (14.0f), juce::Justification::topLeft);
        if (solo) g.drawText ("S", r.reduced (6.0f, 4.0f).removeFromTop (14.0f), juce::Justification::topRight);
        if (muted) g.drawText ("MUTE", r.reduced (6.0f, 4.0f).removeFromTop (14.0f), juce::Justification::topRight);

        g.setFont (sans (12.0f, true));
        g.drawFittedText (proc.getPartSampleName (p), r.reduced (6.0f, 6.0f).toNearestInt(),
                          juce::Justification::centred, 2);
    }
}

void PadGrid::mouseDown (const juce::MouseEvent& e)
{
    const int p = partAt (e.getPosition());
    if (p < 0) return;
    if (e.mods.isPopupMenu() || e.mods.isCommandDown())
    {
        if (auto* prm = proc.apvts.getParameter (pid (p, "mute")))
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
        return;
    }
    select (p);
    const int ch = juce::jmax (1, getHeight() / 4);
    const float local = (float) (e.y % ch) / (float) ch;
    proc.triggerPad (p, 0.5f + 0.5f * local, true);
    pressed = p;
}

void PadGrid::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0) proc.triggerPad (pressed, 0.0f, false);
    pressed = -1;
}

//------------------------------------------------------------------------------
StepRow::StepRow (ESXProcessor& p, int& selPart, int& selStep, bool& activeM, std::function<void (int)> onSelect)
    : proc (p), part (selPart), step (selStep), activeMode (activeM), select (std::move (onSelect)) {}

void StepRow::paint (juce::Graphics& g)
{
    auto& pat = proc.bank[(size_t) proc.currentPattern.load()];
    auto& pp = pat.parts[part];
    const int last = juce::jlimit (1, 16, pat.lastStep.load());
    const int cur = proc.isPlaying.load() ? proc.displayStep.load() : -1;
    const float w = (float) getWidth() / 16.0f;
    const auto col = partColour (part);
    const uint32_t mask = pp.activeMask.load();

    for (int i = 0; i < 16; ++i)
    {
        const float x = (float) i * w;
        // playhead LED
        g.setColour (cur == i ? orange : juce::Colour (0xff2a1a10));
        g.fillRoundedRectangle (x + w * 0.5f - 7.0f, 1.0f, 14.0f, 6.0f, 2.0f);

        auto r = juce::Rectangle<float> (x + 2.0f, 12.0f, w - 4.0f, (float) getHeight() - 14.0f);
        const auto sd = unpackStep (pp.steps[i].load());
        const bool act = ((mask >> i) & 1u) != 0;
        const bool inRange = i < last;

        juce::Colour fill = (i / 4) % 2 == 0 ? panelHi : panelHi.brighter (0.12f);
        if (! inRange) fill = panel.darker (0.5f);
        else if (sd.on) fill = act ? col : col.darker (0.75f);

        g.setColour (fill);
        g.fillRoundedRectangle (r, 6.0f);

        if (sd.on && inRange)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            const float bh = (r.getHeight() - 12.0f) * (float) sd.vel / 127.0f;
            g.fillRoundedRectangle (r.getX() + 6.0f, r.getBottom() - 6.0f - bh, 5.0f, bh, 2.0f);
            if (sd.roll) { g.setFont (sans (10.0f, true)); g.drawText ("ROLL", r.removeFromBottom (14.0f), juce::Justification::centredRight); }
        }
        if (! act && inRange)
        {
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.drawLine (r.getX() + 8.0f, r.getBottom() - 8.0f, r.getRight() - 8.0f, r.getY() + 8.0f, 1.5f);
        }
        if (cur == i)
        {
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.fillRoundedRectangle (r, 6.0f);
        }
        g.setColour (i == step ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 6.0f, i == step ? 2.0f : 1.0f);

        g.setColour (sd.on ? juce::Colours::black.withAlpha (0.8f) : dim);
        g.setFont (sans (11.0f, true));
        g.drawText (juce::String (i + 1), r.reduced (5.0f, 3.0f), juce::Justification::topLeft);
    }
}

void StepRow::mouseDown (const juce::MouseEvent& e)
{
    const int i = (int) ((float) e.x / ((float) getWidth() / 16.0f));
    if (i < 0 || i > 15) return;
    auto& pat = proc.bank[(size_t) proc.currentPattern.load()];
    auto& pp = pat.parts[part];

    if (e.mods.isPopupMenu()) { select (i); return; }   // right click = select only (for step edit)

    if (activeMode)
        pp.activeMask.store (pp.activeMask.load() ^ (1u << i));
    else
    {
        auto sd = unpackStep (pp.steps[i].load());
        sd.on = ! sd.on;
        pp.steps[i].store (packStep (sd));
        if (sd.on) proc.triggerPad (part, (float) sd.vel / 127.0f, true);
    }
    select (i);
    repaint();
}

//------------------------------------------------------------------------------
SongGrid::SongGrid (ESXProcessor& p, int& selSlot, std::function<void()> onSelect)
    : proc (p), sel (selSlot), select (std::move (onSelect)) {}

void SongGrid::paint (juce::Graphics& g)
{
    const float cw = (float) getWidth() / 16.0f, ch = (float) getHeight() / 4.0f;
    const int len = proc.songLen.load();
    const bool live = proc.songMode.load() && proc.isPlaying.load();
    for (int i = 0; i < NumSongSlots; ++i)
    {
        auto r = juce::Rectangle<float> ((float) (i % 16) * cw, (float) (i / 16) * ch, cw, ch).reduced (2.0f);
        const bool used = i < len;
        g.setColour (used ? partColour (proc.songPattern[i].load() / 4 % 16).darker (0.25f) : panelHi.darker (0.3f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (i == sel ? juce::Colours::white : juce::Colours::black.withAlpha (0.4f));
        g.drawRoundedRectangle (r, 4.0f, i == sel ? 2.0f : 1.0f);
        if (live && i == proc.songPosDisplay.load() && used)
        {
            g.setColour (orange);
            g.drawRoundedRectangle (r.reduced (3.0f), 3.0f, 2.0f);
        }
        g.setColour (used ? juce::Colours::black : dim);
        g.setFont (sans (10.0f, true));
        g.drawText (juce::String (i + 1), r.reduced (3.0f), juce::Justification::topLeft);
        if (used)
        {
            const int pidx = proc.songPattern[i].load();
            g.setFont (sans (13.0f, true));
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + pidx / 16)) + juce::String (pidx % 16 + 1).paddedLeft ('0', 2),
                        r, juce::Justification::centred);
            g.setFont (sans (10.0f, true));
            g.drawText ("x" + juce::String (proc.songRepeat[i].load()), r.reduced (3.0f), juce::Justification::bottomRight);
        }
    }
}

void SongGrid::mouseDown (const juce::MouseEvent& e)
{
    const int cx = (int) ((float) e.x / ((float) getWidth() / 16.0f));
    const int cy = (int) ((float) e.y / ((float) getHeight() / 4.0f));
    if (cx < 0 || cx > 15 || cy < 0 || cy > 3) return;
    sel = cy * 16 + cx;
    select();
    repaint();
}

void Lcd::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0805));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colour (0xff3a2a18));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.5f);
    g.setColour (amber);
    for (int i = 0; i < 3; ++i)
    {
        g.setFont (mono (i == 0 ? 17.0f : 14.0f, i == 0));
        g.drawText (lines[i], getLocalBounds().reduced (10, 4).withTrimmedTop (i * 20 + 1).withHeight (20),
                    juce::Justification::centredLeft);
    }
}
}   // namespace gui

//==============================================================================
juce::String ESXEditor::patternName (int idx)
{
    return juce::String::charToString ((juce::juce_wchar) ('A' + idx / 16)) + juce::String (idx % 16 + 1).paddedLeft ('0', 2);
}

ESXEditor::ESXEditor (ESXProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      pads (p, selPart, [this] (int part) { selectPart (part); }),
      steps (p, selPart, selStep, activeMode, [this] (int s) { selectStep (s); }),
      songGrid (p, songSel, [this] { refreshSongControls(); })
{
    setLookAndFeel (&lnf);
    setSize (1200, 668);

    auto& ap = proc.apvts;

    // ---- top bar
    for (auto* b : { &playBtn, &recBtn, &motionRecBtn, &songBtn, &syncBtn })
        addAndMakeVisible (b);
    playBtn.onClick = [this] { proc.togglePlay(); };
    recBtn.setClickingTogglesState (true);
    recBtn.onClick = [this] { proc.recording.store (recBtn.getToggleState()); };
    motionRecBtn.setClickingTogglesState (true);
    motionRecBtn.onClick = [this] { proc.motionRec.store (motionRecBtn.getToggleState()); };
    songBtn.setClickingTogglesState (true);
    songBtn.onClick = [this] { proc.songMode.store (songBtn.getToggleState()); };
    syncBtn.setClickingTogglesState (true);
    syncAtt = std::make_unique<ButtonAtt> (ap, "hostsync", syncBtn);
    recBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0242a));
    motionRecBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0242a));

    for (auto* k : { &tempoK, &swingK, &masterK }) addAndMakeVisible (k);
    tempoK.attach (ap, "tempo");
    swingK.attach (ap, "swing");
    masterK.attach (ap, "master");
    addAndMakeVisible (lcd);

    // ---- pads / steps
    addAndMakeVisible (pads);
    addAndMakeVisible (steps);

    // ---- page buttons
    for (auto* b : { &pagePartBtn, &pageFxBtn, &pageSongBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (101);
        addAndMakeVisible (b);
    }
    pagePartBtn.setToggleState (true, juce::dontSendNotification);
    pagePartBtn.onClick = [this] { setPage (0); };
    pageFxBtn.onClick   = [this] { setPage (1); };
    pageSongBtn.onClick = [this] { setPage (2); };

    // ---- part page
    sampleBox.addItemList (SampleBank::names(), 1);
    ftypeBox.addItemList (filterTypes, 1);
    lfoDestBox.addItemList (lfoDests, 1);
    chokeBox.addItemList (chokeGroups, 1);
    for (auto* c : { &sampleBox, &ftypeBox, &lfoDestBox, &chokeBox }) addAndMakeVisible (c);
    sampleBox.onChange = [this]
    {
        if (! updatingPart) proc.selectBuiltinSample (selPart, sampleBox.getSelectedItemIndex());
    };
    for (auto* b : { &loadBtn, &revBtn, &loopBtn, &muteBtn, &soloBtn }) addAndMakeVisible (b);
    for (auto* b : { &revBtn, &loopBtn, &muteBtn, &soloBtn }) b->setClickingTogglesState (true);
    muteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0242a));
    loadBtn.onClick = [this] { chooseSample(); };
    userLabel.setColour (juce::Label::textColourId, gui::amber);
    userLabel.setFont (sans (12.0f, true));
    addAndMakeVisible (userLabel);
    for (auto* l : { &ftypeLabel, &lfoLabel, &chokeLabel }) { styleLabel (*l); addAndMakeVisible (l); }

    struct Def { const char* title; const char* key; int motion; };
    const Def defs[] = {
        { "LEVEL", "level", MLevel }, { "PAN", "pan", MPan }, { "PITCH", "pitch", MPitch }, { "START", "start", -1 },
        { "ATTACK", "attack", -1 }, { "DECAY", "decay", MDecay }, { "DRIVE", "drive", -1 },
        { "CUTOFF", "cutoff", MCutoff }, { "RESO", "reso", MReso }, { "LFO RATE", "lfo_rate", -1 },
        { "LFO DEPTH", "lfo_depth", -1 }, { "CRUSH", "crush", -1 }, { "DELAY SEND", "dsend", MDelaySend },
        { "REVERB SEND", "rsend", MReverbSend } };
    for (auto& d : defs)
    {
        PartKnob pk { std::make_unique<gui::Knob> (d.title, d.motion >= 0), d.key, d.motion };
        addAndMakeVisible (*pk.knob);
        if (d.motion >= 0)
        {
            const int m = d.motion;
            pk.knob->motionBtn.onClick = [this, m]
            {
                pattern().parts[selPart].motionOn.fetch_and (~(1u << m));
            };
        }
        partKnobs.push_back (std::move (pk));
    }

    // ---- FX page
    dlyTimeBox.addItemList (delayTimes, 1);
    addAndMakeVisible (dlyTimeBox);
    dlyTimeAtt = std::make_unique<ComboAtt> (ap, "dly_time", dlyTimeBox);
    styleLabel (dlyTimeLabel);
    addAndMakeVisible (dlyTimeLabel);
    struct FxDef { const char* title; const char* id; };
    const FxDef fx[] = { { "DLY FEEDBACK", "dly_fb" }, { "DLY RETURN", "dly_ret" }, { "RVB SIZE", "rvb_size" },
                         { "RVB DAMP", "rvb_damp" }, { "RVB RETURN", "rvb_ret" }, { "EQ LOW", "eq_low" },
                         { "EQ MID", "eq_mid" }, { "EQ HIGH", "eq_high" }, { "COMP", "comp" }, { "DRIVE", "mdrive" } };
    for (auto& f : fx)
    {
        auto k = std::make_unique<gui::Knob> (f.title);
        k->attach (ap, f.id);
        addAndMakeVisible (*k);
        fxKnobs.push_back (std::move (k));
    }

    // ---- song page
    addAndMakeVisible (songGrid);
    for (auto* s : { &songPatSlider, &songRepSlider }) { s->setNumDecimalPlacesToDisplay (0); addAndMakeVisible (s); }
    songPatSlider.setRange (1, NumPatterns, 1);
    songRepSlider.setRange (1, 16, 1);
    songPatSlider.onValueChange = [this]
    {
        if (songSel < proc.songLen.load()) proc.songPattern[songSel].store ((int) songPatSlider.getValue() - 1);
    };
    songRepSlider.onValueChange = [this]
    {
        if (songSel < proc.songLen.load()) proc.songRepeat[songSel].store ((int) songRepSlider.getValue());
    };
    for (auto* l : { &songPatLabel, &songRepLabel }) { styleLabel (*l); addAndMakeVisible (l); }
    styleLabel (songHint, 11.0f);
    songHint.setText ("Pick a slot, then use ADD / INSERT to store the current pattern. Enable SONG in the top bar to play the chain.",
                      juce::dontSendNotification);
    addAndMakeVisible (songHint);
    for (auto* b : { &songAddBtn, &songInsBtn, &songDelBtn, &songClrBtn }) addAndMakeVisible (b);
    songAddBtn.onClick = [this] { proc.currentPattern.load(); proc.songInsert (proc.songLen.load()); refreshSongControls(); };
    songInsBtn.onClick = [this] { proc.songInsert (songSel); refreshSongControls(); };
    songDelBtn.onClick = [this] { proc.songDelete (songSel); refreshSongControls(); };
    songClrBtn.onClick = [this] { proc.songClear(); songSel = 0; refreshSongControls(); };

    // ---- step edit + pattern controls
    for (auto* b : { &stepModeBtn, &activeModeBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (102);
        addAndMakeVisible (b);
    }
    stepModeBtn.setToggleState (true, juce::dontSendNotification);
    stepModeBtn.onClick = [this] { activeMode = false; };
    activeModeBtn.onClick = [this] { activeMode = true; };

    rollBtn.setClickingTogglesState (true);
    addAndMakeVisible (rollBtn);
    rollBtn.onClick = [this] { const bool on = rollBtn.getToggleState(); modifyStep ([on] (StepData& s) { s.roll = on; }); };

    velS.setRange (1, 127, 1); gateS.setRange (0, 127, 1); probS.setRange (1, 100, 1); lastS.setRange (1, 16, 1);
    for (auto* s : { &velS, &gateS, &probS, &lastS })
    {
        s->setNumDecimalPlacesToDisplay (0);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 38, 18);
        addAndMakeVisible (s);
    }
    gateS.textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("FULL") : juce::String (v / 16.0, 2); };
    velS.onValueChange  = [this] { const int v = (int) velS.getValue();  modifyStep ([v] (StepData& s) { s.vel = v; }); };
    gateS.onValueChange = [this] { const int v = (int) gateS.getValue(); modifyStep ([v] (StepData& s) { s.gate = v; }); };
    probS.onValueChange = [this] { const int v = (int) probS.getValue(); modifyStep ([v] (StepData& s) { s.prob = v; }); };
    lastS.onValueChange = [this] { pattern().lastStep.store ((int) lastS.getValue()); };
    for (auto* l : { &velLabel, &gateLabel, &probLabel, &lastLabel, &resLabel }) { styleLabel (*l); addAndMakeVisible (l); }
    styleLabel (stepLabel, 13.0f);
    stepLabel.setColour (juce::Label::textColourId, gui::amber);
    addAndMakeVisible (stepLabel);

    for (auto* b : { &patBtn, &prevBtn, &nextBtn, &copyBtn, &pasteBtn, &clearBtn, &randBtn, &clrPartBtn, &clrMotionBtn })
        addAndMakeVisible (b);
    patBtn.onClick = [this] { showPatternMenu(); };
    prevBtn.onClick = [this] { proc.requestPattern ((proc.currentPattern.load() + NumPatterns - 1) % NumPatterns); };
    nextBtn.onClick = [this] { proc.requestPattern ((proc.currentPattern.load() + 1) % NumPatterns); };
    copyBtn.onClick = [this] { clipboard->copyFrom (pattern()); clipboardValid = true; };
    pasteBtn.onClick = [this] { if (clipboardValid) pattern().copyFrom (*clipboard); };
    clearBtn.onClick = [this] { pattern().clear(); };
    clrPartBtn.onClick = [this] { pattern().parts[selPart].clear(); };
    clrMotionBtn.onClick = [this] { pattern().parts[selPart].motionOn.store (0); };
    randBtn.onClick = [this]
    {
        auto& pat = pattern();
        auto& pp = pat.parts[selPart];
        const int last = pat.lastStep.load();
        for (int i = 0; i < NumSteps; ++i)
        {
            StepData sd;
            sd.on = i < last && rnd.nextFloat() < (i % 4 == 0 ? 0.55f : 0.28f);
            sd.vel = 70 + rnd.nextInt (58);
            pp.steps[i].store (packStep (sd));
        }
    };
    resBox.addItemList (resolutions, 1);
    addAndMakeVisible (resBox);
    resBox.onChange = [this] { pattern().resolution.store (resBox.getSelectedItemIndex()); };

    selectPart (0);
    selectStep (0);
    setPage (0);
    startTimerHz (30);
}

ESXEditor::~ESXEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void ESXEditor::selectPart (int p)
{
    updatingPart = true;
    selPart = p;
    auto& ap = proc.apvts;

    sampleAtt.reset(); ftypeAtt.reset(); lfoDestAtt.reset(); chokeAtt.reset();
    revAtt.reset(); loopAtt.reset(); muteAtt.reset(); soloAtt.reset();

    sampleAtt  = std::make_unique<ComboAtt> (ap, pid (p, "sample"), sampleBox);
    ftypeAtt   = std::make_unique<ComboAtt> (ap, pid (p, "ftype"), ftypeBox);
    lfoDestAtt = std::make_unique<ComboAtt> (ap, pid (p, "lfo_dest"), lfoDestBox);
    chokeAtt   = std::make_unique<ComboAtt> (ap, pid (p, "choke"), chokeBox);
    revAtt  = std::make_unique<ButtonAtt> (ap, pid (p, "rev"), revBtn);
    loopAtt = std::make_unique<ButtonAtt> (ap, pid (p, "loop"), loopBtn);
    muteAtt = std::make_unique<ButtonAtt> (ap, pid (p, "mute"), muteBtn);
    soloAtt = std::make_unique<ButtonAtt> (ap, pid (p, "solo"), soloBtn);
    for (auto& pk : partKnobs) pk.knob->attach (ap, pid (p, pk.key));
    updatingPart = false;

    refreshStepControls (true);
    repaint();
}

void ESXEditor::selectStep (int s)
{
    selStep = s;
    refreshStepControls (true);
}

void ESXEditor::setPage (int newPage)
{
    page = newPage;
    const bool partPage = page == 0, fxPage = page == 1, songPage = page == 2;
    for (auto* c : std::initializer_list<juce::Component*> { &sampleBox, &ftypeBox, &lfoDestBox, &chokeBox, &loadBtn, &revBtn, &loopBtn,
                                                          &muteBtn, &soloBtn, &userLabel, &ftypeLabel, &lfoLabel, &chokeLabel })
        c->setVisible (partPage);
    for (auto& pk : partKnobs) pk.knob->setVisible (partPage);

    dlyTimeBox.setVisible (fxPage);
    dlyTimeLabel.setVisible (fxPage);
    for (auto& k : fxKnobs) k->setVisible (fxPage);

    for (auto* c : std::initializer_list<juce::Component*> { &songGrid, &songPatSlider, &songRepSlider, &songPatLabel, &songRepLabel,
                                                          &songHint, &songAddBtn, &songInsBtn, &songDelBtn, &songClrBtn })
        c->setVisible (songPage);
    resized();
    repaint();
}

void ESXEditor::modifyStep (const std::function<void (StepData&)>& fn)
{
    auto& pp = pattern().parts[selPart];
    auto sd = unpackStep (pp.steps[selStep].load());
    fn (sd);
    pp.steps[selStep].store (packStep (sd));
}

void ESXEditor::refreshStepControls (bool force)
{
    auto& pat = pattern();
    const auto sd = unpackStep (pat.parts[selPart].steps[selStep].load());
    stepLabel.setText ("PART " + juce::String (selPart + 1) + "  STEP " + juce::String (selStep + 1), juce::dontSendNotification);
    if (force || ! velS.isMouseButtonDown())  velS.setValue (sd.vel, juce::dontSendNotification);
    if (force || ! gateS.isMouseButtonDown()) gateS.setValue (sd.gate, juce::dontSendNotification);
    if (force || ! probS.isMouseButtonDown()) probS.setValue (sd.prob, juce::dontSendNotification);
    if (force || ! lastS.isMouseButtonDown()) lastS.setValue (pat.lastStep.load(), juce::dontSendNotification);
    rollBtn.setToggleState (sd.roll, juce::dontSendNotification);
    resBox.setSelectedItemIndex (juce::jlimit (0, 2, pat.resolution.load()), juce::dontSendNotification);
}

void ESXEditor::refreshSongControls()
{
    const bool valid = songSel < proc.songLen.load();
    songPatSlider.setEnabled (valid);
    songRepSlider.setEnabled (valid);
    if (valid)
    {
        songPatSlider.setValue (proc.songPattern[songSel].load() + 1, juce::dontSendNotification);
        songRepSlider.setValue (proc.songRepeat[songSel].load(), juce::dontSendNotification);
    }
    songGrid.repaint();
}

void ESXEditor::showPatternMenu()
{
    juce::PopupMenu menu;
    for (int bankIdx = 0; bankIdx < 4; ++bankIdx)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 16; ++i)
        {
            const int idx = bankIdx * 16 + i;
            sub.addItem (idx + 1, patternName (idx), true, idx == proc.currentPattern.load());
        }
        menu.addSubMenu ("Bank " + juce::String::charToString ((juce::juce_wchar) ('A' + bankIdx)), sub);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patBtn),
                        [this] (int r) { if (r > 0) proc.requestPattern (r - 1); });
}

void ESXEditor::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser> ("Load sample for part " + juce::String (selPart + 1),
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    const int part = selPart;
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, part] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && ! proc.loadUserSample (part, f))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load failed",
                                                                          "Could not read " + f.getFileName());
                          });
}

//==============================================================================
void ESXEditor::timerCallback()
{
    // decay pad flashes
    for (auto& f : proc.partFlash)
    {
        const float v = f.load();
        if (v > 0.001f) f.store (v * 0.82f);
    }

    playBtn.setToggleState (proc.isPlaying.load(), juce::dontSendNotification);
    recBtn.setToggleState (proc.recording.load(), juce::dontSendNotification);
    motionRecBtn.setToggleState (proc.motionRec.load(), juce::dontSendNotification);
    songBtn.setToggleState (proc.songMode.load(), juce::dontSendNotification);

    auto& pat = pattern();
    const int curPat = proc.currentPattern.load();
    const int req = proc.requestedPattern.load();
    patBtn.setButtonText (patternName (curPat) + (req >= 0 && req != curPat ? " > " + patternName (req) : juce::String()));

    const auto& pp = pat.parts[selPart];
    const uint32_t mo = pp.motionOn.load();
    for (auto& pk : partKnobs)
        if (pk.motion >= 0) pk.knob->setMotionActive ((mo & (1u << pk.motion)) != 0);

    refreshStepControls (false);

    lcd.lines[0] = "PTN " + patternName (curPat) + "   " + juce::String (proc.currentBpm.load(), 1) + " BPM";
    lcd.lines[1] = "PART " + juce::String (selPart + 1).paddedLeft ('0', 2) + " " + proc.getPartSampleName (selPart).toUpperCase();
    const int ds = proc.displayStep.load();
    lcd.lines[2] = juce::String (proc.isPlaying.load() ? ">" : "-") + " STEP " + juce::String (ds >= 0 && proc.isPlaying.load() ? ds + 1 : 0).paddedLeft ('0', 2)
                   + "/" + juce::String (pat.lastStep.load())
                   + (proc.songMode.load() ? "  SONG " + juce::String (proc.songPosDisplay.load() + 1) : juce::String())
                   + (proc.recording.load() ? "  REC" : juce::String());
    lcd.repaint();

    userLabel.setText (proc.partHasUserSample (selPart) ? "USER: " + proc.getPartSampleName (selPart) : juce::String(),
                       juce::dontSendNotification);

    pads.repaint();
    steps.repaint();
    if (page == 2) songGrid.repaint();
    repaint (getWidth() - 70, 8, 60, 84);   // meter
}

//==============================================================================
void ESXEditor::paint (juce::Graphics& g)
{
    g.fillAll (gui::bg);

    // title
    g.setColour (gui::textCol);
    g.setFont (sans (30.0f, true));
    g.drawText ("electribe", 20, 8, 160, 40, juce::Justification::centredLeft);
    g.setColour (gui::orange);
    g.drawText ("X", 148, 8, 40, 40, juce::Justification::centredLeft);
    g.setColour (gui::dim);
    g.setFont (sans (11.0f, true));
    g.drawText ("SAMPLING / SEQUENCING SYNTH  -  ESX-1 STYLE", 20, 48, 300, 16, juce::Justification::centredLeft);

    g.setColour (gui::panel);
    g.fillRoundedRectangle (342.0f, 100.0f, 842.0f, 336.0f, 10.0f);
    g.fillRoundedRectangle (16.0f, 440.0f, 1168.0f, 102.0f, 10.0f);
    g.fillRoundedRectangle (16.0f, 548.0f, 1168.0f, 44.0f, 10.0f);
    g.fillRoundedRectangle (16.0f, 598.0f, 1168.0f, 56.0f, 10.0f);

    // meters
    const float l = juce::jlimit (0.0f, 1.0f, proc.meterL.load()), r = juce::jlimit (0.0f, 1.0f, proc.meterR.load());
    for (int c = 0; c < 2; ++c)
    {
        const float v = c == 0 ? l : r;
        auto m = juce::Rectangle<float> ((float) getWidth() - 56.0f + (float) c * 20.0f, 12.0f, 14.0f, 76.0f);
        g.setColour (juce::Colour (0xff0b0b0d));
        g.fillRoundedRectangle (m, 3.0f);
        g.setColour (v > 0.95f ? juce::Colour (0xffe0242a) : (v > 0.7f ? gui::amber : juce::Colour (0xff3ad06a)));
        g.fillRoundedRectangle (m.withTrimmedTop (m.getHeight() * (1.0f - v)), 3.0f);
    }
}

void ESXEditor::resized()
{
    // top bar
    playBtn.setBounds (340, 14, 70, 32);
    recBtn.setBounds (414, 14, 60, 32);
    motionRecBtn.setBounds (478, 14, 100, 32);
    songBtn.setBounds (582, 14, 60, 32);
    syncBtn.setBounds (646, 14, 90, 32);
    tempoK.setBounds (760, 4, 96, 94);
    swingK.setBounds (860, 4, 96, 94);
    masterK.setBounds (960, 4, 96, 94);

    lcd.setBounds (190, 6, 140, 88);

    pads.setBounds (16, 108, 320, 320);
    steps.setBounds (24, 444, 1152, 94);

    pagePartBtn.setBounds (352, 108, 70, 26);
    pageFxBtn.setBounds (426, 108, 70, 26);
    pageSongBtn.setBounds (500, 108, 70, 26);

    auto area = juce::Rectangle<int> (352, 140, 822, 290);

    if (page == 0)
    {
        auto row = area.removeFromTop (30);
        sampleBox.setBounds (row.removeFromLeft (210));
        row.removeFromLeft (6);
        loadBtn.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (8);
        revBtn.setBounds (row.removeFromLeft (76));
        row.removeFromLeft (4);
        loopBtn.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (4);
        muteBtn.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (4);
        soloBtn.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (8);
        chokeLabel.setBounds (row.removeFromLeft (42));
        chokeBox.setBounds (row.removeFromLeft (70));
        userLabel.setBounds (area.removeFromTop (18).withTrimmedLeft (2));

        const int kw = 116, kh = 100;
        for (size_t i = 0; i < partKnobs.size(); ++i)
            partKnobs[i].knob->setBounds (area.getX() + (int) (i % 7) * kw, area.getY() + (int) (i / 7) * (kh + 2), kw - 6, kh);

        const int cy = area.getY() + 2 * (kh + 2) + 4;
        ftypeLabel.setBounds (area.getX(), cy, 50, 24);
        ftypeBox.setBounds (area.getX() + 52, cy, 100, 24);
        lfoLabel.setBounds (area.getX() + 180, cy, 70, 24);
        lfoDestBox.setBounds (area.getX() + 252, cy, 100, 24);
    }
    else if (page == 1)
    {
        dlyTimeLabel.setBounds (area.getX(), area.getY() + 4, 80, 24);
        dlyTimeBox.setBounds (area.getX() + 84, area.getY() + 4, 90, 24);
        const int kw = 116, kh = 110;
        for (size_t i = 0; i < fxKnobs.size(); ++i)
            fxKnobs[i]->setBounds (area.getX() + (int) (i % 5) * kw, area.getY() + 40 + (int) (i / 5) * (kh + 6), kw - 6, kh);
    }
    else
    {
        songGrid.setBounds (area.getX(), area.getY(), 800, 180);
        songHint.setBounds (area.getX(), area.getY() + 184, 800, 18);
        songPatLabel.setBounds (area.getX(), area.getY() + 214, 70, 22);
        songPatSlider.setBounds (area.getX() + 72, area.getY() + 214, 240, 22);
        songRepLabel.setBounds (area.getX() + 340, area.getY() + 214, 70, 22);
        songRepSlider.setBounds (area.getX() + 412, area.getY() + 214, 200, 22);
        songAddBtn.setBounds (area.getX(), area.getY() + 248, 80, 28);
        songInsBtn.setBounds (area.getX() + 86, area.getY() + 248, 80, 28);
        songDelBtn.setBounds (area.getX() + 172, area.getY() + 248, 80, 28);
        songClrBtn.setBounds (area.getX() + 258, area.getY() + 248, 90, 28);
    }

    // step edit row
    stepModeBtn.setBounds (26, 554, 60, 32);
    activeModeBtn.setBounds (90, 554, 100, 32);
    stepLabel.setBounds (202, 554, 170, 32);
    velLabel.setBounds (376, 554, 28, 32);
    velS.setBounds (404, 556, 170, 28);
    gateLabel.setBounds (586, 554, 36, 32);
    gateS.setBounds (622, 556, 170, 28);
    probLabel.setBounds (804, 554, 40, 32);
    probS.setBounds (844, 556, 150, 28);
    rollBtn.setBounds (1006, 554, 70, 32);

    // pattern row
    patBtn.setBounds (26, 606, 110, 40);
    prevBtn.setBounds (140, 606, 34, 40);
    nextBtn.setBounds (178, 606, 34, 40);
    copyBtn.setBounds (226, 606, 60, 40);
    pasteBtn.setBounds (290, 606, 60, 40);
    clearBtn.setBounds (354, 606, 60, 40);
    randBtn.setBounds (418, 606, 76, 40);
    clrPartBtn.setBounds (498, 606, 76, 40);
    clrMotionBtn.setBounds (578, 606, 92, 40);
    lastLabel.setBounds (690, 606, 76, 40);
    lastS.setBounds (766, 610, 200, 32);
    resLabel.setBounds (990, 606, 34, 40);
    resBox.setBounds (1026, 612, 80, 28);
}
