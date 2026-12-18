#include "PluginEditor.h"
#include "Vault.h"

using namespace esx;

namespace
{
juce::Font mono (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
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
void setupSlider (juce::Slider& s, double lo, double hi, double step, int textW = 54)
{
    s.setRange (lo, hi, step);
    s.setNumDecimalPlacesToDisplay (0);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, false, textW, 18);
}
}

//==============================================================================
namespace gui
{
juce::String patternName (int idx)
{
    return juce::String::charToString ((juce::juce_wchar) ('A' + idx / 64)) + juce::String (idx % 64 + 1).paddedLeft ('0', 2);
}

juce::String noteName (int note)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[note % 12]) + juce::String (note / 12 - 1);
}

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
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 15);
    addAndMakeVisible (slider);
    if (hasMotion)
    {
        motionBtn.setClickingTogglesState (false);
        motionBtn.setTooltip ("Motion sequence recorded - click to clear");
        addAndMakeVisible (motionBtn);
    }
}

void Knob::attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    att.reset();
    get = nullptr;
    slider.onValueChange = nullptr;
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, id, slider);
}

void Knob::bindPlain (double lo, double hi, double step, int decimals,
                      std::function<double()> getter, std::function<void (double)> setter)
{
    att.reset();
    slider.setRange (lo, hi, step);
    slider.setNumDecimalPlacesToDisplay (decimals);
    get = std::move (getter);
    slider.onValueChange = [this, s = std::move (setter)] { s (slider.getValue()); };
    refresh();
}

void Knob::refresh()
{
    if (get && ! slider.isMouseButtonDown())
        slider.setValue (get(), juce::dontSendNotification);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    titleLabel.setBounds (r.removeFromTop (14));
    slider.setBounds (r);
    if (hasMotion) motionBtn.setBounds (getWidth() - 22, 14, 20, 16);
}

//------------------------------------------------------------------------------
PadGrid::PadGrid (ESXProcessor& p, int& selPart, std::function<void (int)> onSelect)
    : proc (p), sel (selPart), select (std::move (onSelect)) {}

int PadGrid::partAt (juce::Point<int> pt) const
{
    const int cw = juce::jmax (1, getWidth() / 4), ch = juce::jmax (1, getHeight() / 6);
    const int cx = pt.x / cw, cy = pt.y / ch;
    if (cx < 0 || cx > 3 || cy < 0 || cy > 5) return -1;
    const int p = cy * 4 + cx;
    return p < NumParts ? p : -1;
}

void PadGrid::paint (juce::Graphics& g)
{
    const float cw = (float) getWidth() / 4.0f, ch = (float) getHeight() / 6.0f;
    for (int p = 0; p < NumParts; ++p)
    {
        auto r = juce::Rectangle<float> ((float) (p % 4) * cw, (float) (p / 4) * ch, cw, ch).reduced (3.0f);
        const bool muted = proc.apvts.getRawParameterValue (pid (p, "mute"))->load() > 0.5f;
        const bool solo  = proc.apvts.getRawParameterValue (pid (p, "solo"))->load() > 0.5f;
        const float flash = proc.partFlash[p].load();

        auto col = partColour (p);
        g.setColour (muted ? panelHi : col.darker (0.55f).interpolatedWith (col, juce::jlimit (0.0f, 1.0f, flash)));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (p == sel ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 8.0f, p == sel ? 2.5f : 1.0f);

        g.setColour (muted ? dim : juce::Colours::black.withAlpha (0.88f));
        g.setFont (sans (10.0f, true));
        auto top = r.reduced (6.0f, 4.0f).removeFromTop (14.0f);
        const bool tag = muted || solo;
        g.drawText (partNames[p], tag ? top.withTrimmedRight (30.0f) : top, juce::Justification::topLeft);
        if (muted) g.drawText ("M", top, juce::Justification::topRight);
        else if (solo) g.drawText ("S", top, juce::Justification::topRight);

        g.setFont (sans (11.0f, true));
        g.drawFittedText (proc.getPartSampleName (p), r.reduced (6.0f, 2.0f).toNearestInt().withTrimmedTop (14),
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
    if (partTypes[p] == Accent) return;
    const int ch = juce::jmax (1, getHeight() / 6);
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
StepRow::StepRow (ESXProcessor& p, int& selPart, int& selStep, int& bar, bool& accM, std::function<void (int, bool)> onClick)
    : proc (p), part (selPart), step (selStep), curBar (bar), accentMode (accM), click (std::move (onClick)) {}

void StepRow::paint (juce::Graphics& g)
{
    auto& pat = proc.bank[(size_t) proc.currentPattern.load()];
    auto& pp = pat.parts[part];
    const int total = pat.totalSteps();
    const int cur = proc.isPlaying.load() ? proc.displayStep.load() : -1;
    const float w = (float) getWidth() / 16.0f;
    const auto col = partColour (part);

    for (int i = 0; i < 16; ++i)
    {
        const int idx = curBar * 16 + i;
        const float x = (float) i * w;
        g.setColour (cur == idx ? orange : juce::Colour (0xff2a1a10));
        g.fillRoundedRectangle (x + w * 0.5f - 8.0f, 1.0f, 16.0f, 6.0f, 2.0f);

        auto r = juce::Rectangle<float> (x + 2.0f, 12.0f, w - 4.0f, (float) getHeight() - 14.0f);
        const auto sd = unpackStep (pp.steps[idx].load());
        const bool inRange = idx < total;
        const bool acc = (partTypes[part] == Synth || part == synthAccentPart) ? pat.synthAccented (idx) : pat.accented (idx);

        juce::Colour fill = (i / 4) % 2 == 0 ? panelHi : panelHi.brighter (0.12f);
        if (! inRange) fill = panel.darker (0.5f);
        else if (sd.on) fill = col;
        g.setColour (fill);
        g.fillRoundedRectangle (r, 6.0f);

        if (sd.on && inRange)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            const float bh = juce::jmax (0.0f, (r.getHeight() - 30.0f) * (float) sd.vel / 127.0f);
            g.fillRoundedRectangle (r.getX() + 6.0f, r.getBottom() - 6.0f - bh, 5.0f, bh, 2.0f);
            g.setFont (sans (10.0f, true));
            if (sd.roll) g.drawText ("ROLL", r.reduced (4.0f, 14.0f), juce::Justification::topRight);
            if (sd.tie)  g.drawText ("TIE", r.reduced (4.0f, 4.0f), juce::Justification::bottomRight);
            if (isNotePart (part))
                g.drawText (noteName (sd.note), r.reduced (4.0f, 4.0f), juce::Justification::bottomLeft);
            else if (partTypes[part] == Slice)
                g.drawText (juce::String (sd.note - 35), r.reduced (4.0f, 4.0f), juce::Justification::bottomLeft);
        }
        if (acc && inRange)
        {
            g.setColour (accentMode ? orange : amber);
            g.fillEllipse (r.getRight() - 14.0f, r.getY() + 14.0f, 8.0f, 8.0f);
        }
        if (cur == idx) { g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRoundedRectangle (r, 6.0f); }
        g.setColour (idx == step ? juce::Colours::white : juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 6.0f, idx == step ? 2.0f : 1.0f);

        g.setColour (sd.on && inRange ? juce::Colours::black.withAlpha (0.85f) : dim);
        g.setFont (sans (11.0f, true));
        g.drawText (juce::String (idx + 1), r.reduced (5.0f, 3.0f), juce::Justification::topLeft);
    }
}

void StepRow::mouseDown (const juce::MouseEvent& e)
{
    const int i = (int) ((float) e.x / ((float) getWidth() / 16.0f));
    if (i < 0 || i > 15) return;
    click (curBar * 16 + i, e.mods.isPopupMenu());
    repaint();
}

//------------------------------------------------------------------------------
SongGrid::SongGrid (ESXProcessor& p, int& selSong, int& selSlot, int& page, std::function<void()> onSelect)
    : proc (p), song (selSong), sel (selSlot), pageIdx (page), select (std::move (onSelect)) {}

void SongGrid::paint (juce::Graphics& g)
{
    const float cw = (float) getWidth() / 16.0f, ch = (float) getHeight() / 4.0f;
    const int len = proc.songLen[song].load();
    const bool live = proc.songMode.load() && proc.isPlaying.load() && proc.currentSong.load() == song;
    for (int i = 0; i < 64; ++i)
    {
        const int slot = pageIdx * 64 + i;
        auto r = juce::Rectangle<float> ((float) (i % 16) * cw, (float) (i / 16) * ch, cw, ch).reduced (2.0f);
        const bool used = slot < len;
        g.setColour (used ? partColour ((proc.songPattern[song][slot].load() / 64) * 4 + 1).darker (0.2f) : panelHi.darker (0.3f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (slot == sel ? juce::Colours::white : juce::Colours::black.withAlpha (0.4f));
        g.drawRoundedRectangle (r, 4.0f, slot == sel ? 2.0f : 1.0f);
        if (live && used && slot == proc.songPosDisplay.load())
        {
            g.setColour (orange);
            g.drawRoundedRectangle (r.reduced (3.0f), 3.0f, 2.0f);
        }
        g.setColour (used ? juce::Colours::black : dim);
        g.setFont (sans (10.0f, true));
        g.drawText (juce::String (slot + 1), r.reduced (3.0f), juce::Justification::topLeft);
        if (used)
        {
            g.setFont (sans (13.0f, true));
            g.drawText (patternName (proc.songPattern[song][slot].load()), r, juce::Justification::centred);
            g.setFont (sans (10.0f, true));
            g.drawText ("x" + juce::String (proc.songRepeat[song][slot].load()), r.reduced (3.0f), juce::Justification::bottomRight);
        }
    }
}

void SongGrid::mouseDown (const juce::MouseEvent& e)
{
    const int cx = (int) ((float) e.x / ((float) getWidth() / 16.0f));
    const int cy = (int) ((float) e.y / ((float) getHeight() / 4.0f));
    if (cx < 0 || cx > 15 || cy < 0 || cy > 3) return;
    sel = pageIdx * 64 + cy * 16 + cx;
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
    int y = 6;
    for (int i = 0; i < 3; ++i)
    {
        g.setFont (mono (i == 0 ? 17.0f : 14.0f, i == 0));
        const int h = i == 0 ? 26 : 22;
        g.drawText (lines[i], 12, y, getWidth() - 20, h, juce::Justification::centredLeft);
        y += h + 2;
    }
}

void Ribbon::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0b0d));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (panelHi);
    for (int i = 1; i < 32; ++i)
        g.drawVerticalLine ((int) (r.getWidth() * (float) i / 32.0f), 8.0f, r.getHeight() - 8.0f);
    g.setColour (down ? orange : dim);
    g.setFont (sans (12.0f, true));
    g.drawText ("RIBBON  -  HOLD TO ARPEGGIATE  -  LEFT = SHORT GATE, RIGHT = LONG GATE", r.reduced (12.0f, 0.0f), juce::Justification::centredLeft);
    if (down)
    {
        g.setColour (orange);
        g.fillRoundedRectangle (pos * r.getWidth() - 4.0f, 4.0f, 8.0f, r.getHeight() - 8.0f, 3.0f);
    }
}
}   // namespace gui

//==============================================================================
ESXEditor::ESXEditor (ESXProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      pads (p, selPart, [this] (int part) { selectPart (part); }),
      steps (p, selPart, selStep, curBar, accentMode, [this] (int s, bool right) { clickStep (s, right); }),
      ribbon (p),
      songGrid (p, songSel, songSlot, songPage, [this] { refreshAll (true); })
{
    setLookAndFeel (&lnf);
    setSize (1280, 744);
    auto& ap = proc.apvts;

    // ---------------------------------------------------------------- top bar
    for (auto* b : { &playBtn, &recBtn, &mrecBtn, &mseqBtn, &songBtn, &syncBtn, &tapBtn }) addAndMakeVisible (b);
    for (auto* b : { &recBtn, &mrecBtn, &mseqBtn, &songBtn, &syncBtn }) b->setClickingTogglesState (true);
    playBtn.onClick = [this] { proc.togglePlay(); };
    recBtn.onClick  = [this] { proc.recording.store (recBtn.getToggleState()); };
    mrecBtn.onClick = [this] { proc.motionRec.store (mrecBtn.getToggleState()); };
    mseqBtn.onClick = [this]
    {
        proc.motionTrigHold.store (mseqBtn.getToggleState());
        mseqBtn.setButtonText (mseqBtn.getToggleState() ? "TRIG HOLD" : "SMOOTH");
    };
    songBtn.onClick = [this] { proc.songMode.store (songBtn.getToggleState()); };
    tapBtn.onClick = [this] { tapTempo(); };
    syncAtt = std::make_unique<ButtonAtt> (ap, "hostsync", syncBtn);
    recBtn.setColour (juce::TextButton::buttonOnColourId, gui::red);
    mrecBtn.setColour (juce::TextButton::buttonOnColourId, gui::red);

    addAndMakeVisible (masterK); masterK.attach (ap, "master");
    addAndMakeVisible (tubeK);   tubeK.attach (ap, "tube");
    addAndMakeVisible (lcd);

    static const char* modeNames[NumModes] = { "PATTERN", "PART EDIT", "STEP EDIT", "SONG", "SAMPLE", "GLOBAL" };
    for (int m = 0; m < NumModes; ++m)
    {
        modeBtns[m].setButtonText (modeNames[m]);
        modeBtns[m].setClickingTogglesState (true);
        modeBtns[m].setRadioGroupId (201);
        modeBtns[m].onClick = [this, m] { setMode (m); };
        addAndMakeVisible (modeBtns[m]);
    }

    // ---------------------------------------------------------------- pads / steps / ribbon
    addAndMakeVisible (pads);
    addAndMakeVisible (steps);
    for (int b = 0; b < 8; ++b)
    {
        barBtns[b].setButtonText ("BAR " + juce::String (b + 1));
        barBtns[b].setClickingTogglesState (true);
        barBtns[b].setRadioGroupId (202);
        barBtns[b].onClick = [this, b] { curBar = b; steps.repaint(); };
        addAndMakeVisible (barBtns[b]);
    }
    barBtns[0].setToggleState (true, juce::dontSendNotification);
    accentBtn.setClickingTogglesState (true);
    accentBtn.setTooltip ("Edit accent steps instead of notes");
    accentBtn.onClick = [this] { accentMode = accentBtn.getToggleState(); steps.repaint(); };
    addAndMakeVisible (accentBtn);

    addAndMakeVisible (ribbon);
    rangeS.setRange (1, 3, 1);
    rangeS.setValue (proc.arpRange.load(), juce::dontSendNotification);
    rangeS.onValueChange = [this]
    {
        proc.arpRange.store ((int) rangeS.getValue());
        rangeBox.setSelectedId ((int) rangeS.getValue(), juce::dontSendNotification);
    };
    addAndMakeVisible (rangeS);
    for (int pp : { 12, 13, 16, 17, 18, 19, 20 }) arpPartBox.addItem (partNames[pp], pp + 1);
    arpPartBox.setSelectedId (proc.arpPart.load() + 1, juce::dontSendNotification);
    arpPartBox.onChange = [this] { proc.arpPart.store (arpPartBox.getSelectedId() - 1); };
    addAndMakeVisible (arpPartBox);
    styleLabel (arpLabel);
    addAndMakeVisible (arpLabel);

    // ---------------------------------------------------------------- PART EDIT
    ampEgBox.addItemList (ampEgModes, 1);   rollTypeBox.addItemList (rollTypes, 1); fxSelBox.addItemList (fxSelects, 1);
    outBox.addItemList (outBuses, 1);       modTypeBox.addItemList (modTypes, 1);   modDestBox.addItemList (modDests, 1);
    fTypeBox.addItemList (filterTypes, 1);
    for (auto* c : { &ampEgBox, &rollTypeBox, &fxSelBox, &outBox, &modTypeBox, &modDestBox, &fTypeBox }) reg (PartMode, *c);
    for (auto* b : { &rollBtn, &reverseBtn, &fxSendBtn, &accentSwBtn, &swingSwBtn, &muteBtn, &soloBtn, &modSyncBtn })
    {
        reg (PartMode, *b);
        b->setClickingTogglesState (true);
    }
    muteBtn.setColour (juce::TextButton::buttonOnColourId, gui::red);
    for (auto* l : { &ampEgLabel, &rollTypeLabel, &fxSelLabel, &outLabel, &modTypeLabel, &modDestLabel, &fTypeLabel })
    { styleLabel (*l); reg (PartMode, *l); }
    styleLabel (partInfo, 12.0f);
    partInfo.setColour (juce::Label::textColourId, gui::amber);
    reg (PartMode, partInfo);

    static const char* knobTitles[NumMParams] = { "PITCH", "EG TIME", "PAN", "LEVEL", "START", "SPEED", "DEPTH", "CUTOFF", "RESO", "EG INT", "EDIT 1", "EDIT 2", "DRIVE" };
    for (int m = 0; m < NumMParams; ++m)
    {
        PartKnob pk { std::make_unique<gui::Knob> (knobTitles[m], true), mKeys[m], m };
        reg (PartMode, *pk.knob);
        pk.knob->motionBtn.onClick = [this, m]
        {
            for (auto& l : pattern().lanes)
                if (l.part.load() == selPart && l.param.load() == m) l.clear();
        };
        partKnobs.push_back (std::move (pk));
    }

    // ---------------------------------------------------------------- synth oscillator (PART EDIT, synth parts only)
    oscTypeBox.addItemList (oscTypes, 1);
    reg (PartMode, oscTypeBox);
    reg (PartMode, tuneK);
    oscTypeBox.onChange = [this] { if (! updatingPart) refreshAll (true); };

    // ---------------------------------------------------------------- PATTERN
    reg (PatternMode, tempoK);
    reg (PatternMode, swingK);
    tempoK.bindPlain (20.0, 300.0, 0.1, 1, [this] { return pattern().tempoX10.load() / 10.0; },
                      [this] (double v) { pattern().tempoX10.store ((int) std::round (v * 10.0)); });
    swingK.bindPlain (50, 75, 1, 0, [this] { return (double) pattern().swing.load(); },
                      [this] (double v) { pattern().swing.store ((int) v); });
    refreshers.push_back ([this] { tempoK.refresh(); swingK.refresh(); });

    barsBox.addItemList ({ "1", "2", "3", "4", "5", "6", "7", "8" }, 1);
    beatBox.addItemList (beatNames, 1);
    chainBox.addItemList (fxChains, 1);
    for (auto* c : { &barsBox, &beatBox, &chainBox }) reg (PatternMode, *c);
    barsBox.onChange  = [this] { pattern().bars.store (barsBox.getSelectedId()); };
    beatBox.onChange  = [this] { pattern().beat.store (beatBox.getSelectedId() - 1); };
    chainBox.onChange = [this] { pattern().fxChain.store (chainBox.getSelectedId() - 1); };
    setupSlider (lastS, 1, 16, 1, 40);
    reg (PatternMode, lastS);
    lastS.onValueChange = [this] { pattern().lastStep.store ((int) lastS.getValue()); };
    for (auto* l : { &barsLabel, &beatLabel, &lastLabel, &chainLabel }) { styleLabel (*l); reg (PatternMode, *l); }
    styleLabel (laneInfo, 11.0f);
    reg (PatternMode, laneInfo);

    for (auto* b : { &patBtn, &prevBtn, &nextBtn, &copyBtn, &pasteBtn, &clearBtn, &randBtn, &shiftLBtn, &shiftRBtn, &clrPartBtn, &clrLanesBtn })
        reg (PatternMode, *b);
    patBtn.onClick = [this] { showPatternMenu(); };
    prevBtn.onClick = [this] { proc.requestPattern ((proc.currentPattern.load() + NumPatterns - 1) % NumPatterns); };
    nextBtn.onClick = [this] { proc.requestPattern ((proc.currentPattern.load() + 1) % NumPatterns); };
    copyBtn.onClick = [this] { clipboard->copyFrom (pattern()); clipboardValid = true; };
    pasteBtn.onClick = [this] { if (clipboardValid) pattern().copyFrom (*clipboard); };
    clearBtn.onClick = [this] { pattern().clear(); };
    clrPartBtn.onClick = [this] { pattern().parts[selPart].clear(); };
    clrLanesBtn.onClick = [this] { for (auto& l : pattern().lanes) l.clear(); };
    randBtn.onClick = [this]
    {
        auto& pat = pattern();
        const int total = pat.totalSteps();
        for (int i = 0; i < MaxSteps; ++i)
        {
            StepData sd;
            sd.on = i < total && rnd.nextFloat() < (i % 4 == 0 ? 0.55f : 0.28f);
            sd.vel = 70 + rnd.nextInt (58);
            sd.note = defaultStepNote (selPart, i);
            pat.parts[selPart].steps[i].store (packStep (sd));
        }
    };
    auto shift = [this] (int dir)
    {
        auto& pat = pattern();
        const int total = pat.totalSteps();
        std::vector<uint32_t> v ((size_t) total);
        for (int i = 0; i < total; ++i) v[(size_t) ((i + dir + total) % total)] = pat.parts[selPart].steps[i].load();
        for (int i = 0; i < total; ++i) pat.parts[selPart].steps[i].store (v[(size_t) i]);
    };
    shiftLBtn.onClick = [shift] { shift (-1); };
    shiftRBtn.onClick = [shift] { shift (1); };

    for (auto* b : { &compareBtn, &clrChainBtn }) reg (PatternMode, *b);
    compareBtn.setTooltip ("Store the pattern, then press again to swap between the edited and the stored version");
    compareBtn.onClick = [this]
    {
        auto& pat = pattern();
        const int idx = proc.currentPattern.load();
        if (compareIdx != idx)
        {
            compareSlot->copyFrom (pat);
            compareIdx = idx;
            compareBtn.setButtonText ("A/B SWAP");
            return;
        }
        esx::Pattern tmp;
        tmp.copyFrom (pat);
        pat.copyFrom (*compareSlot);
        compareSlot->copyFrom (tmp);
    };
    clrChainBtn.onClick = [this] { proc.chainClear(); refreshAll (true); };
    styleLabel (psInfo, 11.0f);
    reg (PatternMode, psInfo);
    for (int i = 0; i < 16; ++i)
    {
        psBtn[i].setButtonText ("--");
        reg (PatternMode, psBtn[i]);
        psBtn[i].onClick = [this, i]
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
                proc.patternSet[i].store (proc.currentPattern.load());
            else if (proc.patternSet[i].load() >= 0)
            {
                if (mods.isShiftDown()) proc.chainAppend (proc.patternSet[i].load());
                else proc.requestPattern (proc.patternSet[i].load());
            }
            refreshAll (true);
        };
    }

    for (int k = 0; k < NumFx; ++k)
    {
        fxTypeBox[k].addItemList (fxTypeNames, 1);
        reg (PatternMode, fxTypeBox[k]);
        fxTypeBox[k].onChange = [this, k]
        {
            pattern().fxType[k].store (fxTypeBox[k].getSelectedId() - 1);
            refreshAll (true);
        };
        fxLabel[k].setText ("FX" + juce::String (k + 1), juce::dontSendNotification);
        styleLabel (fxLabel[k], 13.0f);
        reg (PatternMode, fxLabel[k]);
        for (int ab = 0; ab < 2; ++ab)
        {
            fxKnob[k][ab] = std::make_unique<gui::Knob> (ab == 0 ? "A" : "B");
            reg (PatternMode, *fxKnob[k][ab]);
            fxKnob[k][ab]->bindPlain (0, 127, 1, 0,
                [this, k, ab] { return (double) (ab == 0 ? pattern().fxA[k].load() : pattern().fxB[k].load()); },
                [this, k, ab] (double v)
                {
                    (ab == 0 ? pattern().fxA[k] : pattern().fxB[k]).store ((int) v);
                    proc.recordFxMotion (k, ab, (int) v);
                });
        }
    }

    // ---------------------------------------------------------------- STEP EDIT
    setupSlider (noteS, 0, 127, 1, 80);
    setupSlider (velS, 1, 127, 1);
    setupSlider (gateS, 0, 512, 1, 70);
    setupSlider (trigS, 0, 23, 1);
    noteS.textFromValueFunction = [] (double v) { return gui::noteName ((int) v) + " (" + juce::String ((int) v) + ")"; };
    gateS.textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("DEFAULT") : juce::String (v * 0.25, 2); };
    for (auto* s : { &noteS, &velS, &gateS, &trigS }) reg (StepMode, *s);
    noteS.onValueChange = [this]
    {
        const int v = (int) noteS.getValue();
        modifyStep ([v] (StepData& s) { s.note = v; });
        if (isNotePart (selPart)) lastKbNote = v;
    };
    velS.onValueChange  = [this] { const int v = (int) velS.getValue();  modifyStep ([v] (StepData& s) { s.vel = v; }); };
    gateS.onValueChange = [this] { const int v = (int) gateS.getValue(); modifyStep ([v] (StepData& s) { s.gate = v; }); };
    trigS.onValueChange = [this] { const int v = (int) trigS.getValue(); modifyStep ([v] (StepData& s) { s.trig = v; }); };
    for (auto* l : { &noteLabel, &velLabel, &gateLabel, &trigLabel }) { styleLabel (*l); reg (StepMode, *l); }
    styleLabel (stepInfo, 14.0f);
    stepInfo.setColour (juce::Label::textColourId, gui::amber);
    reg (StepMode, stepInfo);
    for (auto* b : { &tieBtn, &stepRollBtn, &stepAccentBtn, &stepOnBtn }) { reg (StepMode, *b); b->setClickingTogglesState (true); }
    tieBtn.onClick = [this] { const bool on = tieBtn.getToggleState(); modifyStep ([on] (StepData& s) { s.tie = on; }); };
    stepRollBtn.onClick = [this] { const bool on = stepRollBtn.getToggleState(); modifyStep ([on] (StepData& s) { s.roll = on; }); };
    stepOnBtn.onClick = [this] { const bool on = stepOnBtn.getToggleState(); modifyStep ([on] (StepData& s) { s.on = on; }); };
    stepAccentBtn.onClick = [this]
    {
        if (partTypes[selPart] == Synth) pattern().setSynthAccent (selStep, stepAccentBtn.getToggleState());
        else pattern().setAccent (selStep, stepAccentBtn.getToggleState());
    };

    // ---------------------------------------------------------------- SONG
    for (int s = 0; s < NumSongs; ++s) songBox.addItem ("SONG " + juce::String (s + 1).paddedLeft ('0', 2), s + 1);
    reg (SongMode, songBox);
    songBox.onChange = [this]
    {
        proc.currentSong.store (songBox.getSelectedId() - 1);
        songSel = proc.currentSong.load(); songSlot = 0;
        refreshAll (true);
    };
    reg (SongMode, songGrid);
    for (int i = 0; i < 4; ++i)
    {
        songPageBtn[i].setButtonText (juce::String (i * 64 + 1) + "-" + juce::String (i * 64 + 64));
        songPageBtn[i].setClickingTogglesState (true);
        songPageBtn[i].setRadioGroupId (203);
        songPageBtn[i].onClick = [this, i] { songPage = i; songGrid.repaint(); };
        reg (SongMode, songPageBtn[i]);
    }
    songPageBtn[0].setToggleState (true, juce::dontSendNotification);
    for (auto* b : { &songAddBtn, &songInsBtn, &songDelBtn, &songClrBtn }) reg (SongMode, *b);
    setupSlider (songPatS, 1, NumPatterns, 1, 60);
    setupSlider (songRepS, 1, 16, 1, 40);
    songPatS.textFromValueFunction = [] (double v) { return gui::patternName ((int) v - 1); };
    reg (SongMode, songPatS); reg (SongMode, songRepS);
    songPatS.onValueChange = [this]
    {
        if (songSlot < proc.songLen[songSel].load()) proc.songPattern[songSel][songSlot].store ((int) songPatS.getValue() - 1);
    };
    songRepS.onValueChange = [this]
    {
        if (songSlot < proc.songLen[songSel].load()) proc.songRepeat[songSel][songSlot].store ((int) songRepS.getValue());
    };
    for (auto* l : { &songLabel, &songPatLabel, &songRepLabel }) { styleLabel (*l); reg (SongMode, *l); }
    styleLabel (songHint, 11.0f);
    songHint.setText ("ADD / INSERT store the current pattern. Enable SONG in the top bar and press PLAY to run the chain.", juce::dontSendNotification);
    reg (SongMode, songHint);
    songAddBtn.onClick = [this] { proc.songInsert (songSel, proc.songLen[songSel].load(), proc.currentPattern.load()); refreshAll (true); };
    songInsBtn.onClick = [this] { proc.songInsert (songSel, songSlot, proc.currentPattern.load()); refreshAll (true); };
    songDelBtn.onClick = [this] { proc.songDelete (songSel, songSlot); refreshAll (true); };
    songClrBtn.onClick = [this] { proc.songClear (songSel); songSlot = 0; refreshAll (true); };

    // ---------------------------------------------------------------- SAMPLE
    sampleBox.addItemList (SampleBank::names(), 1);
    sliceBox.addItemList (sliceCounts, 1);
    for (auto* c : { &sampleBox, &sliceBox }) reg (SampleMode, *c);
    for (auto* b : { &loadBtn, &normBtn }) reg (SampleMode, *b);
    setupSlider (stretchS, 1, 128, 1, 50);
    reg (SampleMode, stretchS);
    for (auto* l : { &sampleLabel, &sliceLabel, &stretchLabel }) { styleLabel (*l); reg (SampleMode, *l); }
    styleLabel (sampleInfo, 12.0f);
    sampleInfo.setColour (juce::Label::textColourId, gui::amber);
    reg (SampleMode, sampleInfo);
    sampleBox.onChange = [this] { if (! updatingPart) proc.selectBuiltinSample (selPart, sampleBox.getSelectedItemIndex()); };
    loadBtn.onClick = [this] { chooseSample(); };
    normBtn.onClick = [this] { proc.normaliseSample (selPart); };

    // ---------------------------------------------------------------- SOUND VAULT
    vaultList.setModel (&vaultModel);
    vaultList.setRowHeight (24);
    vaultList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0b0b0d));
    vaultSearch.setTextToShowWhenEmpty ("search...", gui::dim);
    vaultSearch.onTextChange = [this] { vaultRescan(); };
    styleLabel (vaultTitle, 12.0f);
    vaultTitle.setColour (juce::Label::textColourId, gui::orange);
    styleLabel (vaultStatus, 11.0f);
    for (auto* c : std::initializer_list<juce::Component*> { &vaultList, &vaultSearch, &vaultLoadBtn, &vaultAddBtn, &vaultRenBtn,
                                                              &vaultDelBtn, &vaultOpenBtn, &vaultRescanBtn, &vaultTitle, &vaultStatus })
        reg (SampleMode, *c);
    vaultLoadBtn.onClick = [this] { vaultLoad(); };
    vaultAddBtn.onClick = [this] { vaultAdd(); };
    vaultRenBtn.onClick = [this] { vaultRename(); };
    vaultDelBtn.onClick = [this] { vaultDelete(); };
    vaultOpenBtn.onClick = [this] { Vault::folder().revealToUser(); };
    vaultRescanBtn.onClick = [this] { vaultRescan(); };
    vaultRescan();

    // ---------------------------------------------------------------- GLOBAL
    setupSlider (chKb1S, 1, 16, 1, 40); setupSlider (chKb2S, 1, 16, 1, 40); setupSlider (chDrumS, 0, 16, 1, 40); setupSlider (rootS, 24, 96, 1, 60);
    rootS.textFromValueFunction = [] (double v) { return gui::noteName ((int) v); };
    for (auto* s : { &chKb1S, &chKb2S, &chDrumS, &rootS }) reg (GlobalMode, *s);
    chKb1S.setValue (proc.midiChKb1.load(), juce::dontSendNotification);
    chKb2S.setValue (proc.midiChKb2.load(), juce::dontSendNotification);
    chDrumS.setValue (proc.midiChDrum.load(), juce::dontSendNotification);
    rootS.setValue (proc.arpRoot.load(), juce::dontSendNotification);
    chKb1S.onValueChange = [this] { proc.midiChKb1.store ((int) chKb1S.getValue()); };
    chKb2S.onValueChange = [this] { proc.midiChKb2.store ((int) chKb2S.getValue()); };
    chDrumS.onValueChange = [this] { proc.midiChDrum.store ((int) chDrumS.getValue()); };
    rootS.onValueChange = [this] { proc.arpRoot.store ((int) rootS.getValue()); };
    scaleBox.addItemList (arpScales, 1);
    rangeBox.addItemList ({ "1 OCTAVE", "2 OCTAVES", "3 OCTAVES" }, 1);
    scaleBox.setSelectedId (proc.arpScale.load() + 1, juce::dontSendNotification);
    rangeBox.setSelectedId (proc.arpRange.load(), juce::dontSendNotification);
    scaleBox.onChange = [this] { proc.arpScale.store (scaleBox.getSelectedId() - 1); };
    rangeBox.onChange = [this] { proc.arpRange.store (rangeBox.getSelectedId()); rangeS.setValue (rangeBox.getSelectedId(), juce::dontSendNotification); };
    reg (GlobalMode, scaleBox); reg (GlobalMode, rangeBox);
    for (int k = 0; k < 5; ++k)
    {
        chSynthS[k].setSliderStyle (juce::Slider::LinearHorizontal);
        setupSlider (chSynthS[k], 1, 16, 1, 40);
        chSynthS[k].setValue (proc.midiChSynth[k].load(), juce::dontSendNotification);
        chSynthS[k].onValueChange = [this, k] { proc.midiChSynth[k].store ((int) chSynthS[k].getValue()); };
        chSynthLabel[k].setText ("SYNTH " + juce::String (k + 1) + " CH", juce::dontSendNotification);
        styleLabel (chSynthLabel[k]);
        reg (GlobalMode, chSynthS[k]); reg (GlobalMode, chSynthLabel[k]);
    }
    setupSlider (transposeS, -24, 24, 1, 50);
    transposeS.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) v); };
    transposeS.setValue (proc.transpose.load(), juce::dontSendNotification);
    transposeS.onValueChange = [this] { proc.transpose.store ((int) transposeS.getValue()); };
    styleLabel (transposeLabel);
    reg (GlobalMode, transposeS); reg (GlobalMode, transposeLabel);
    ccBtn.setClickingTogglesState (true);
    ccBtn.setToggleState (proc.midiCcEnabled.load(), juce::dontSendNotification);
    ccBtn.setTooltip ("Knobs <-> MIDI CC 16-28 on the part's channel");
    ccBtn.onClick = [this] { proc.midiCcEnabled.store (ccBtn.getToggleState()); };
    extClkBtn.setClickingTogglesState (true);
    extClkBtn.setTooltip ("Follow incoming MIDI clock; Start/Stop control the transport");
    extClkAtt = std::make_unique<ButtonAtt> (ap, "extclock", extClkBtn);
    reg (GlobalMode, ccBtn); reg (GlobalMode, extClkBtn);
    for (auto* l : { &chKb1Label, &chKb2Label, &chDrumLabel, &scaleLabel, &rangeLabel, &rootLabel, &noteTitle }) { styleLabel (*l); reg (GlobalMode, *l); }
    for (int i = 0; i < NumParts; ++i)
    {
        noteMapLabel[i].setText (partNames[i], juce::dontSendNotification);
        styleLabel (noteMapLabel[i]);
        if (isNotePart (i) || partTypes[i] == Accent || partTypes[i] == AudioIn) continue;
        reg (GlobalMode, noteMapLabel[i]);
        setupSlider (noteMapS[i], 0, 127, 1, 80);
        noteMapS[i].textFromValueFunction = [] (double v) { return gui::noteName ((int) v) + " (" + juce::String ((int) v) + ")"; };
        noteMapS[i].setValue (proc.noteMap[i].load(), juce::dontSendNotification);
        noteMapS[i].onValueChange = [this, i] { proc.noteMap[i].store ((int) noteMapS[i].getValue()); };
        if (isNotePart (i) || partTypes[i] == Accent || partTypes[i] == AudioIn) continue;
        reg (GlobalMode, noteMapS[i]);
    }

    selectPart (0);
    selStep = 0;
    setMode (PartMode);
    refreshAll (true);
    startTimerHz (30);
}

ESXEditor::~ESXEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
int ESXEditor::defaultStepNote (int part, int stepIdx) const
{
    if (partTypes[part] == Slice)
        return 36 + stepIdx % sliceCountValues[juce::jlimit (0, 3, (int) proc.apvts.getRawParameterValue (pid (part, "slice_n"))->load())];
    if (isNotePart (part)) return lastKbNote;
    return 60;
}

void ESXEditor::clickStep (int absStep, bool right)
{
    auto& pat = pattern();
    if (absStep >= pat.totalSteps() && ! right) return;
    selStep = absStep;
    if (right) { if (mode != StepMode) setMode (StepMode); refreshAll (true); return; }

    if (accentMode)
    {
        if (partTypes[selPart] == Synth || selPart == synthAccentPart) pat.setSynthAccent (absStep, ! pat.synthAccented (absStep));
        else pat.setAccent (absStep, ! pat.accented (absStep));
    }
    else if (mode != StepMode)
    {
        auto& pp = pat.parts[selPart];
        auto sd = unpackStep (pp.steps[absStep].load());
        sd.on = ! sd.on;
        if (sd.on && ! (sd.note > 0 && sd.note != 60 && partTypes[selPart] != Drum))
            sd.note = defaultStepNote (selPart, absStep);
        pp.steps[absStep].store (packStep (sd));
        if (sd.on && partTypes[selPart] != Accent && partTypes[selPart] != AudioIn)
            proc.triggerPad (selPart, (float) sd.vel / 127.0f, true, partTypes[selPart] == Drum ? -1 : sd.note);
    }
    refreshAll (true);
}

void ESXEditor::selectPart (int p)
{
    updatingPart = true;
    selPart = p;
    auto& ap = proc.apvts;

    oscTypeAtt.reset();
    ampEgAtt.reset(); rollTypeAtt.reset(); fxSelAtt.reset(); outAtt.reset(); modTypeAtt.reset(); modDestAtt.reset(); fTypeAtt.reset();
    sampleAtt.reset(); sliceAtt.reset(); stretchAtt.reset();
    rollAtt.reset(); reverseAtt.reset(); fxSendAtt.reset(); accentSwAtt.reset(); swingSwAtt.reset(); muteAtt.reset(); soloAtt.reset(); modSyncAtt.reset();

    oscTypeAtt  = std::make_unique<ComboAtt> (ap, pid (p, "osc_type"), oscTypeBox);
    tuneK.attach (ap, pid (p, "tune"));
    ampEgAtt    = std::make_unique<ComboAtt> (ap, pid (p, "amp_eg"), ampEgBox);
    rollTypeAtt = std::make_unique<ComboAtt> (ap, pid (p, "roll_type"), rollTypeBox);
    fxSelAtt    = std::make_unique<ComboAtt> (ap, pid (p, "fx_sel"), fxSelBox);
    outAtt      = std::make_unique<ComboAtt> (ap, pid (p, "out"), outBox);
    modTypeAtt  = std::make_unique<ComboAtt> (ap, pid (p, "mod_type"), modTypeBox);
    modDestAtt  = std::make_unique<ComboAtt> (ap, pid (p, "mod_dest"), modDestBox);
    fTypeAtt    = std::make_unique<ComboAtt> (ap, pid (p, "f_type"), fTypeBox);
    sampleAtt   = std::make_unique<ComboAtt> (ap, pid (p, "sample"), sampleBox);
    sliceAtt    = std::make_unique<ComboAtt> (ap, pid (p, "slice_n"), sliceBox);
    stretchAtt  = std::make_unique<SliderAtt> (ap, pid (p, "stretch_step"), stretchS);
    rollAtt     = std::make_unique<ButtonAtt> (ap, pid (p, "roll"), rollBtn);
    reverseAtt  = std::make_unique<ButtonAtt> (ap, pid (p, "reverse"), reverseBtn);
    fxSendAtt   = std::make_unique<ButtonAtt> (ap, pid (p, "fx_send"), fxSendBtn);
    accentSwAtt = std::make_unique<ButtonAtt> (ap, pid (p, "accent_sw"), accentSwBtn);
    swingSwAtt  = std::make_unique<ButtonAtt> (ap, pid (p, "swing_sw"), swingSwBtn);
    muteAtt     = std::make_unique<ButtonAtt> (ap, pid (p, "mute"), muteBtn);
    soloAtt     = std::make_unique<ButtonAtt> (ap, pid (p, "solo"), soloBtn);
    modSyncAtt  = std::make_unique<ButtonAtt> (ap, pid (p, "mod_sync"), modSyncBtn);
    for (auto& pk : partKnobs) pk.knob->attach (ap, pid (p, pk.key));
    partKnobs[MPitch].knob->setTitle (isNotePart (p) ? "GLIDE" : "PITCH");
    updatingPart = false;

    refreshAll (true);
    resized();
    repaint();
}

void ESXEditor::setMode (int m)
{
    mode = m;
    for (int i = 0; i < NumModes; ++i)
        for (auto* c : modeComps[i]) c->setVisible (i == mode);
    for (int i = 0; i < NumModes; ++i) modeBtns[i].setToggleState (i == mode, juce::dontSendNotification);
    updatePartWidgets();
    refreshAll (true);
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

void ESXEditor::tapTempo()
{
    const auto now = juce::Time::currentTimeMillis();
    if (! taps.isEmpty() && now - taps.getLast() > 2000) taps.clear();
    taps.add (now);
    while (taps.size() > 5) taps.remove (0);
    if (taps.size() >= 2)
    {
        const double avg = (double) (taps.getLast() - taps.getFirst()) / (double) (taps.size() - 1);
        pattern().tempoX10.store (juce::jlimit (200, 3000, (int) std::round (600000.0 / avg)));
    }
}

void ESXEditor::refreshAll (bool force)
{
    auto& pat = pattern();
    const int total = pat.totalSteps();
    selStep = juce::jlimit (0, MaxSteps - 1, selStep);

    for (auto& r : refreshers) r();

    barsBox.setSelectedId (juce::jlimit (1, 8, pat.bars.load()), juce::dontSendNotification);
    beatBox.setSelectedId (juce::jlimit (0, 3, pat.beat.load()) + 1, juce::dontSendNotification);
    chainBox.setSelectedId (juce::jlimit (0, 3, pat.fxChain.load()) + 1, juce::dontSendNotification);
    if (force || ! lastS.isMouseButtonDown()) lastS.setValue (pat.lastStep.load(), juce::dontSendNotification);
    for (int k = 0; k < NumFx; ++k)
    {
        const int t = juce::jlimit (0, 15, pat.fxType[k].load());
        fxTypeBox[k].setSelectedId (t + 1, juce::dontSendNotification);
        fxKnob[k][0]->setTitle (fxParamA[t]);
        fxKnob[k][1]->setTitle (fxParamB[t]);
        fxKnob[k][0]->refresh();
        fxKnob[k][1]->refresh();
    }

    juce::String lanes;
    int used = 0;
    for (auto& l : pat.lanes)
    {
        const int part = l.part.load(), param = l.param.load();
        if (part < 0) continue;
        ++used;
        const juce::String nm = part == FxLanePart ? "FX" + juce::String (param / 2 + 1) + (param % 2 ? " B" : " A")
                                                   : juce::String (partNames[juce::jlimit (0, NumParts - 1, part)]) + " "
                                                         + mNames[juce::jlimit (0, NumMParams - 1, param)];
        lanes << nm << (l.trigHold.load() ? " [HOLD]   " : "   ");
    }
    laneInfo.setText (used == 0 ? juce::String ("MOTION: none recorded (arm MOTION REC, play, move a knob)")
                                : "MOTION " + juce::String (used) + "/24:  " + lanes,
                      juce::dontSendNotification);

    const auto sd = unpackStep (pat.parts[selPart].steps[selStep].load());
    if (force || ! noteS.isMouseButtonDown()) noteS.setValue (sd.note, juce::dontSendNotification);
    if (force || ! velS.isMouseButtonDown())  velS.setValue (sd.vel, juce::dontSendNotification);
    if (force || ! gateS.isMouseButtonDown()) gateS.setValue (sd.gate, juce::dontSendNotification);
    if (force || ! trigS.isMouseButtonDown()) trigS.setValue (sd.trig, juce::dontSendNotification);
    tieBtn.setToggleState (sd.tie, juce::dontSendNotification);
    stepRollBtn.setToggleState (sd.roll, juce::dontSendNotification);
    stepOnBtn.setToggleState (sd.on, juce::dontSendNotification);
    stepAccentBtn.setToggleState (partTypes[selPart] == Synth ? pat.synthAccented (selStep) : pat.accented (selStep), juce::dontSendNotification);
    stepInfo.setText (juce::String (partNames[selPart]) + "   STEP " + juce::String (selStep + 1) + " / " + juce::String (total)
                      + (selStep >= total ? "   (beyond pattern end)" : ""), juce::dontSendNotification);

    songSel = juce::jlimit (0, NumSongs - 1, proc.currentSong.load());
    songBox.setSelectedId (songSel + 1, juce::dontSendNotification);
    const bool valid = songSlot < proc.songLen[songSel].load();
    songPatS.setEnabled (valid); songRepS.setEnabled (valid);
    if (valid)
    {
        songPatS.setValue (proc.songPattern[songSel][songSlot].load() + 1, juce::dontSendNotification);
        songRepS.setValue (proc.songRepeat[songSel][songSlot].load(), juce::dontSendNotification);
    }
    songGrid.repaint();

    const auto type = partTypes[selPart];
    const bool hasSample = type == Drum || type == Slice || type == Stretch || type == Keyboard
                         || (type == Synth && (int) proc.apvts.getRawParameterValue (pid (selPart, "osc_type"))->load() == 13);
    sampleBox.setEnabled (hasSample);
    loadBtn.setEnabled (hasSample);
    normBtn.setEnabled (hasSample);
    sliceBox.setEnabled (type == Slice);
    stretchS.setEnabled (type == Stretch);
    sampleInfo.setText (juce::String (partNames[selPart]) + ":  " + proc.getPartSampleName (selPart)
                        + (hasSample ? "   (" + juce::String (proc.getPartSampleSeconds (selPart), 2) + " s)" : juce::String()),
                        juce::dontSendNotification);
    partInfo.setText (juce::String (partNames[selPart]) + "  -  " + proc.getPartSampleName (selPart)
                      + (isNotePart (selPart) ? "   (PITCH knob = GLIDE)" : juce::String()), juce::dontSendNotification);
    patBtn.setButtonText (gui::patternName (proc.currentPattern.load()));
    updatePartWidgets();
    if (compareIdx >= 0 && compareIdx != proc.currentPattern.load()) { compareIdx = -1; compareBtn.setButtonText ("A/B STORE"); }
    for (int i = 0; i < 16; ++i)
    {
        const int sp = proc.patternSet[i].load();
        psBtn[i].setButtonText (sp >= 0 ? gui::patternName (sp) : "--");
        psBtn[i].setToggleState (sp >= 0 && sp == proc.currentPattern.load(), juce::dontSendNotification);
    }
    psInfo.setText ("PATTERN SET  (click = switch, Shift = add to chain, Ctrl/Cmd = store current pattern)"
                    + (proc.chainLength() > 0 ? "     CHAIN: " + juce::String (proc.chainLength()) + " queued" : juce::String()),
                    juce::dontSendNotification);
}

void ESXEditor::updatePartWidgets()
{
    const bool synth = partTypes[selPart] == Synth;
    const bool inPart = mode == PartMode;
    oscTypeBox.setVisible (inPart && synth);
    tuneK.setVisible (inPart && synth);
    partKnobs[MEdit1].knob->setVisible (inPart && synth);
    partKnobs[MEdit2].knob->setVisible (inPart && synth);
    partKnobs[MDrive].knob->setVisible (inPart && synth);
    partInfo.setVisible (inPart && ! synth);

    // the sample-based parts have no use for the synth-only reverse switch
    reverseBtn.setEnabled (! synth && partTypes[selPart] != Keyboard);
    if (synth)
    {
        static const char* e1[14] = { "SHAPE", "BALANCE", "CHORD", "DETUNE", "MOD DEPTH", "SHAPE", "MOD DEPTH", "MOD DEPTH", "SHAPING", "OSC2 HARM", "FEEDBACK", "WIDTH", "RATE", "FEEDBACK" };
        static const char* e2[14] = { "OSC2 PITCH", "OSC2 PITCH", "VOICING", "OSC1 PITCH", "MOD PITCH", "MOD PITCH", "MOD PITCH", "HARMONIC", "OSC2 PITCH", "OSC3 HARM", "COMB PITCH", "OFFSET", "COLOR", "COMB PITCH" };
        const int t = juce::jlimit (0, 13, (int) proc.apvts.getRawParameterValue (pid (selPart, "osc_type"))->load());
        partKnobs[MEdit1].knob->setTitle (e1[t]);
        partKnobs[MEdit2].knob->setTitle (e2[t]);
    }
}

void ESXEditor::showPatternMenu()
{
    juce::PopupMenu menu;
    for (int bankIdx = 0; bankIdx < 4; ++bankIdx)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 64; ++i)
        {
            const int idx = bankIdx * 64 + i;
            sub.addItem (idx + 1, gui::patternName (idx), true, idx == proc.currentPattern.load());
        }
        menu.addSubMenu ("Bank " + juce::String::charToString ((juce::juce_wchar) ('A' + bankIdx)), sub);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patBtn),
                        [this] (int r) { if (r > 0) { proc.requestPattern (r - 1); refreshAll (true); } });
}

void ESXEditor::chooseSample()
{
    chooser = std::make_unique<juce::FileChooser> ("Load sample for " + juce::String (partNames[selPart]),
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    const int part = selPart;
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, part] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && ! proc.loadUserSample (part, f))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load failed",
                                                                          "Could not read " + f.getFileName());
                              vaultRescan();
                              refreshAll (true);
                          });
}

//==============================================================================
void ESXEditor::VaultModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= ed.vaultShown.size()) return;
    const auto f = ed.vaultShown[row];
    if (selected) { g.setColour (gui::orange.withAlpha (0.35f)); g.fillRect (0, 0, w, h); }
    g.setColour (gui::textCol);
    g.setFont (sans (13.0f));
    g.drawText (f.getFileNameWithoutExtension(), 8, 0, w - 90, h, juce::Justification::centredLeft, true);
    g.setColour (gui::dim);
    g.setFont (sans (11.0f));
    g.drawText (juce::File::descriptionOfSizeInBytes (f.getSize()), w - 84, 0, 78, h, juce::Justification::centredRight);
}

juce::File ESXEditor::vaultSelected() const
{
    const int r = vaultList.getSelectedRow();
    return r >= 0 && r < vaultShown.size() ? vaultShown[r] : juce::File();
}

void ESXEditor::vaultRescan()
{
    vaultAll = Vault::list();
    vaultShown.clear();
    const auto term = vaultSearch.getText().trim();
    for (auto& f : vaultAll)
        if (term.isEmpty() || f.getFileName().containsIgnoreCase (term)) vaultShown.add (f);
    vaultList.updateContent();
    vaultList.repaint();
    vaultDelArmed = false;
    vaultDelBtn.setButtonText ("DELETE");
    vaultStatus.setText (juce::String (vaultAll.size()) + " FILES  -  " + Vault::folder().getFullPathName(), juce::dontSendNotification);
}

void ESXEditor::vaultLoad()
{
    const auto f = vaultSelected();
    if (! f.existsAsFile()) { vaultStatus.setText ("SELECT A FILE FIRST", juce::dontSendNotification); return; }
    const bool ok = proc.loadUserSample (selPart, f);
    refreshAll (true);
    vaultStatus.setText (ok ? "LOADED '" + f.getFileNameWithoutExtension() + "' INTO " + juce::String (partNames[selPart])
                            : "COULD NOT READ " + f.getFileName(), juce::dontSendNotification);
}

void ESXEditor::vaultAdd()
{
    chooser = std::make_unique<juce::FileChooser> ("Add files to the Sound Vault", juce::File(), Vault::audioWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              int n = 0, bad = 0;
                              for (auto& f : fc.getResults()) (Vault::add (f).existsAsFile() ? n : bad)++;
                              vaultRescan();
                              vaultStatus.setText ("ADDED " + juce::String (n) + " FILE(S)" + (bad ? ", " + juce::String (bad) + " FAILED" : juce::String()),
                                                   juce::dontSendNotification);
                          });
}

void ESXEditor::vaultRename()
{
    const auto f = vaultSelected();
    if (! f.existsAsFile()) return;
    auto* w = new juce::AlertWindow ("Rename sample", "New name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", f.getFileNameWithoutExtension());
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, f] (int r)
    {
        if (r == 1)
        {
            const bool ok = Vault::rename (f, w->getTextEditorContents ("name")).existsAsFile();
            vaultRescan();
            vaultStatus.setText (ok ? "RENAMED" : "RENAME FAILED (NAME EXISTS?)", juce::dontSendNotification);
        }
        delete w;
    }), false);
}

void ESXEditor::vaultDelete()
{
    const auto f = vaultSelected();
    if (! f.existsAsFile()) return;
    if (! vaultDelArmed) { vaultDelArmed = true; vaultDelBtn.setButtonText ("SURE?"); return; }
    const bool ok = Vault::remove (f);
    vaultRescan();
    vaultStatus.setText (ok ? "DELETED" : "DELETE FAILED", juce::dontSendNotification);
}

//==============================================================================
void ESXEditor::timerCallback()
{
    for (auto& f : proc.partFlash)
    {
        const float v = f.load();
        if (v > 0.001f) f.store (v * 0.82f);
    }

    playBtn.setToggleState (proc.isPlaying.load(), juce::dontSendNotification);
    playBtn.setButtonText (proc.isPlaying.load() ? "STOP" : "PLAY");
    recBtn.setToggleState (proc.recording.load(), juce::dontSendNotification);
    mrecBtn.setToggleState (proc.motionRec.load(), juce::dontSendNotification);
    songBtn.setToggleState (proc.songMode.load(), juce::dontSendNotification);

    auto& pat = pattern();
    for (auto& pk : partKnobs)
    {
        bool has = false;
        for (auto& l : pat.lanes) if (l.part.load() == selPart && l.param.load() == pk.motion) { has = true; break; }
        pk.knob->setMotionActive (has);
    }

    // keep the editing widgets in sync with state changed elsewhere (pattern switch, song advance, ...)
    refreshAll (false);

    const int curPat = proc.currentPattern.load(), req = proc.requestedPattern.load();
    const int ds = proc.displayStep.load();
    const bool playing = proc.isPlaying.load();
    lcd.lines[0] = gui::patternName (curPat) + (req >= 0 && req != curPat ? ">" + gui::patternName (req) : juce::String())
                   + "  " + juce::String (proc.currentBpm.load(), 1) + " BPM  BEAT " + beatNames[juce::jlimit (0, 3, pat.beat.load())];
    lcd.lines[1] = juce::String (partNames[selPart]) + "  " + proc.getPartSampleName (selPart).toUpperCase();
    lcd.lines[2] = juce::String (playing ? ">" : "-") + " STEP " + juce::String (playing && ds >= 0 ? ds + 1 : 0).paddedLeft ('0', 3)
                   + "/" + juce::String (pat.totalSteps()).paddedLeft ('0', 3)
                   + (proc.transpose.load() != 0 ? " TR" + juce::String (proc.transpose.load() > 0 ? "+" : "") + juce::String (proc.transpose.load()) : juce::String())
                   + (proc.songMode.load() ? " S" + juce::String (proc.currentSong.load() + 1) + ":" + juce::String (proc.songPosDisplay.load() + 1) : juce::String())
                   + (proc.recording.load() ? " REC" : juce::String()) + (proc.motionRec.load() ? " M.REC" : juce::String());
    lcd.repaint();

    // follow the playhead to the right bar
    if (playing && ds >= 0 && ds / 16 != curBar && ! steps.isMouseButtonDown())
    {
        curBar = juce::jlimit (0, 7, ds / 16);
        for (int b = 0; b < 8; ++b) barBtns[b].setToggleState (b == curBar, juce::dontSendNotification);
    }
    for (int b = 0; b < 8; ++b) barBtns[b].setEnabled (b < pat.bars.load());

    pads.repaint();
    steps.repaint();
    repaint (getWidth() - 90, 8, 80, 90);
}

//==============================================================================
void ESXEditor::paint (juce::Graphics& g)
{
    g.fillAll (gui::bg);

    g.setColour (gui::textCol);
    g.setFont (sans (32.0f, true));
    g.drawText ("electribe", 20, 6, 140, 40, juce::Justification::centredLeft);
    g.setColour (gui::orange);
    g.drawText ("X", 150, 6, 40, 40, juce::Justification::centredLeft);
    g.setColour (gui::dim);
    g.setFont (sans (10.0f, true));
    g.drawText ("SAMPLING / SEQUENCING SYNTH", 20, 46, 190, 14, juce::Justification::centredLeft);
    g.drawText ("ESX-1 STYLE", 20, 60, 190, 14, juce::Justification::centredLeft);

    g.setColour (gui::panel);
    g.fillRoundedRectangle (344.0f, 140.0f, 924.0f, 340.0f, 10.0f);
    g.fillRoundedRectangle (12.0f, 486.0f, 1256.0f, 132.0f, 10.0f);
    g.fillRoundedRectangle (12.0f, 622.0f, 1256.0f, 112.0f, 10.0f);

    auto box = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (gui::panelHi.darker (0.2f));
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.5f);
        g.setColour (gui::orange);
        g.setFont (sans (11.0f, true));
        g.drawText (title, r.getX() + 10, r.getY() + 3, 200, 14, juce::Justification::centredLeft);
    };
    if (mode == PartMode)
    {
        box ({ 352, 148, 566, 214 }, "PART COMMON");
        box ({ 926, 148, 334, 214 }, "MODULATION");
        box ({ 352, 368, 566, 106 }, "FILTER");
        if (partTypes[selPart] == Synth) box ({ 926, 368, 334, 106 }, "OSCILLATOR");
    }
    else if (mode == PatternMode)
    {
        box ({ 352, 148, 300, 148 }, "PATTERN");
        box ({ 660, 148, 600, 148 }, "EFFECT");
    }

    const float l = juce::jlimit (0.0f, 1.0f, proc.meterL.load()), r = juce::jlimit (0.0f, 1.0f, proc.meterR.load());
    for (int c = 0; c < 2; ++c)
    {
        const float v = c == 0 ? l : r;
        auto m = juce::Rectangle<float> ((float) getWidth() - 62.0f + (float) c * 22.0f, 12.0f, 14.0f, 80.0f);
        g.setColour (juce::Colour (0xff0b0b0d));
        g.fillRoundedRectangle (m, 3.0f);
        g.setColour (v > 0.95f ? gui::red : (v > 0.7f ? gui::amber : juce::Colour (0xff3ad06a)));
        g.fillRoundedRectangle (m.withTrimmedTop (m.getHeight() * (1.0f - v)), 3.0f);
    }
}

void ESXEditor::resized()
{
    if (partKnobs.size() < (size_t) NumMParams || ! fxKnob[NumFx - 1][1]) return;   // still constructing
    // ---- top bar
    lcd.setBounds (214, 8, 330, 90);
    playBtn.setBounds (556, 10, 72, 34);
    recBtn.setBounds (632, 10, 56, 34);
    mrecBtn.setBounds (692, 10, 100, 34);
    mseqBtn.setBounds (796, 10, 86, 34);
    songBtn.setBounds (556, 52, 72, 34);
    syncBtn.setBounds (632, 52, 90, 34);
    tapBtn.setBounds (726, 52, 60, 34);
    masterK.setBounds (940, 0, 104, 100);
    tubeK.setBounds (1050, 0, 104, 100);

    for (int m = 0; m < NumModes; ++m) modeBtns[m].setBounds (352 + m * 154, 104, 148, 30);

    pads.setBounds (12, 140, 324, 336);

    // ---- bottom
    for (int b = 0; b < 8; ++b) barBtns[b].setBounds (22 + b * 74, 492, 70, 24);
    accentBtn.setBounds (630, 492, 90, 24);
    steps.setBounds (20, 520, 1240, 94);

    ribbon.setBounds (22, 632, 1020, 92);
    rangeS.setBounds (1052, 632, 24, 92);
    arpLabel.setBounds (1086, 632, 170, 20);
    arpPartBox.setBounds (1086, 656, 170, 26);

    if (mode == PartMode)
    {
        const int kw = 108, kh = 96;
        for (int i = 0; i < 5; ++i) partKnobs[(size_t) i].knob->setBounds (360 + i * (kw + 4), 168, kw, kh);
        ampEgLabel.setBounds (362, 270, 60, 20);       ampEgBox.setBounds (362, 290, 110, 24);
        rollBtn.setBounds (482, 290, 66, 24);
        rollTypeLabel.setBounds (556, 270, 70, 20);    rollTypeBox.setBounds (556, 290, 60, 24);
        reverseBtn.setBounds (626, 290, 86, 24);
        fxSelLabel.setBounds (722, 270, 70, 20);       fxSelBox.setBounds (722, 290, 80, 24);
        fxSendBtn.setBounds (810, 290, 100, 24);
        outLabel.setBounds (362, 322, 60, 20);         outBox.setBounds (420, 320, 100, 24);
        accentSwBtn.setBounds (532, 320, 90, 24);
        swingSwBtn.setBounds (628, 320, 90, 24);
        muteBtn.setBounds (724, 320, 90, 24);
        soloBtn.setBounds (820, 320, 90, 24);
        partKnobs[MModSpeed].knob->setBounds (934, 168, kw, kh);
        partKnobs[MModDepth].knob->setBounds (1048, 168, kw, kh);
        modTypeLabel.setBounds (936, 270, 60, 20);     modTypeBox.setBounds (936, 290, 110, 24);
        modDestLabel.setBounds (1056, 270, 60, 20);    modDestBox.setBounds (1056, 290, 110, 24);
        modSyncBtn.setBounds (936, 320, 110, 24);
        partKnobs[MCutoff].knob->setBounds (360, 384, kw, 88);
        partKnobs[MReso].knob->setBounds (474, 384, kw, 88);
        partKnobs[MEgInt].knob->setBounds (588, 384, kw, 88);
        fTypeLabel.setBounds (706, 392, 60, 20);       fTypeBox.setBounds (706, 414, 110, 24);
        partKnobs[MDrive].knob->setBounds (826, 384, 90, 88);
        oscTypeBox.setBounds (934, 388, 316, 22);
        partKnobs[MEdit1].knob->setBounds (934, 410, 100, 64);
        partKnobs[MEdit2].knob->setBounds (1040, 410, 100, 64);
        tuneK.setBounds (1146, 410, 100, 64);
        partInfo.setBounds (934, 392, 320, 24);
    }
    else if (mode == PatternMode)
    {
        tempoK.setBounds (358, 168, 104, 100);
        swingK.setBounds (466, 168, 104, 100);
        patBtn.setBounds (578, 176, 64, 36);
        prevBtn.setBounds (578, 218, 30, 30);
        nextBtn.setBounds (612, 218, 30, 30);
        compareBtn.setBounds (578, 254, 64, 30);

        barsLabel.setBounds (360, 304, 110, 20);  barsBox.setBounds (360, 324, 90, 26);
        beatLabel.setBounds (460, 304, 60, 20);   beatBox.setBounds (460, 324, 90, 26);
        lastLabel.setBounds (560, 304, 90, 20);   lastS.setBounds (560, 324, 220, 26);

        for (int k = 0; k < NumFx; ++k)
        {
            const int x = 668 + k * 196;
            fxLabel[k].setBounds (x, 164, 40, 20);
            fxTypeBox[k].setBounds (x + 38, 164, 150, 24);
            fxKnob[k][0]->setBounds (x, 190, 92, 100);
            fxKnob[k][1]->setBounds (x + 96, 190, 92, 100);
        }
        chainLabel.setBounds (800, 304, 70, 20);  chainBox.setBounds (800, 324, 220, 26);

        copyBtn.setBounds (360, 364, 70, 28);   pasteBtn.setBounds (434, 364, 70, 28);
        clearBtn.setBounds (508, 364, 120, 28); randBtn.setBounds (632, 364, 90, 28);
        shiftLBtn.setBounds (726, 364, 90, 28); shiftRBtn.setBounds (820, 364, 90, 28);
        clrPartBtn.setBounds (914, 364, 100, 28); clrLanesBtn.setBounds (1018, 364, 120, 28);
        clrChainBtn.setBounds (1142, 364, 108, 28);
        laneInfo.setBounds (360, 396, 890, 28);
        psInfo.setBounds (360, 424, 890, 18);
        for (int i = 0; i < 16; ++i) psBtn[i].setBounds (360 + i * 56, 444, 52, 26);
    }
    else if (mode == StepMode)
    {
        stepInfo.setBounds (362, 156, 700, 26);
        stepOnBtn.setBounds (362, 192, 100, 30);
        tieBtn.setBounds (470, 192, 80, 30);
        stepRollBtn.setBounds (558, 192, 80, 30);
        stepAccentBtn.setBounds (646, 192, 90, 30);
        noteLabel.setBounds (362, 244, 200, 20);   noteS.setBounds (362, 264, 520, 26);
        velLabel.setBounds (362, 296, 200, 20);    velS.setBounds (362, 316, 520, 26);
        gateLabel.setBounds (362, 348, 240, 20);   gateS.setBounds (362, 368, 520, 26);
        trigLabel.setBounds (362, 400, 240, 20);   trigS.setBounds (362, 420, 520, 26);
    }
    else if (mode == SongMode)
    {
        songLabel.setBounds (362, 156, 50, 24);
        songBox.setBounds (414, 156, 120, 26);
        for (int i = 0; i < 4; ++i) songPageBtn[i].setBounds (560 + i * 96, 156, 90, 26);
        songGrid.setBounds (362, 194, 880, 168);
        songHint.setBounds (362, 366, 880, 18);
        songPatLabel.setBounds (362, 392, 70, 24);  songPatS.setBounds (434, 392, 280, 24);
        songRepLabel.setBounds (740, 392, 60, 24);  songRepS.setBounds (802, 392, 200, 24);
        songAddBtn.setBounds (362, 430, 80, 30);    songInsBtn.setBounds (448, 430, 80, 30);
        songDelBtn.setBounds (534, 430, 80, 30);    songClrBtn.setBounds (620, 430, 110, 30);
    }
    else if (mode == SampleMode)
    {
        sampleLabel.setBounds (362, 160, 100, 20);
        sampleBox.setBounds (362, 182, 380, 28);
        loadBtn.setBounds (362, 220, 120, 28);
        normBtn.setBounds (490, 220, 120, 28);
        sampleInfo.setBounds (362, 260, 380, 24);
        sliceLabel.setBounds (362, 310, 120, 20);   sliceBox.setBounds (362, 332, 140, 26);
        stretchLabel.setBounds (362, 380, 150, 20); stretchS.setBounds (362, 402, 380, 26);

        vaultTitle.setBounds (770, 156, 140, 20);
        vaultSearch.setBounds (900, 154, 240, 24);
        vaultList.setBounds (770, 182, 480, 232);
        vaultLoadBtn.setBounds (770, 422, 140, 28);
        vaultAddBtn.setBounds (914, 422, 110, 28);
        vaultRenBtn.setBounds (1028, 422, 70, 28);
        vaultDelBtn.setBounds (1102, 422, 70, 28);
        vaultRescanBtn.setBounds (1176, 422, 74, 28);
        vaultOpenBtn.setBounds (1146, 154, 104, 24);
        vaultStatus.setBounds (770, 452, 480, 20);
    }
    else
    {
        int y = 152;
        auto row = [&] (juce::Label& l, juce::Component& s)
        {
            l.setBounds (362, y, 130, 20); s.setBounds (496, y - 2, 200, 22); y += 24;
        };
        row (chKb1Label, chKb1S);
        row (chKb2Label, chKb2S);
        for (int k = 0; k < 5; ++k) row (chSynthLabel[k], chSynthS[k]);
        row (chDrumLabel, chDrumS);
        scaleLabel.setBounds (730, 152, 90, 20);      scaleBox.setBounds (822, 150, 200, 24);
        rangeLabel.setBounds (730, 180, 90, 20);      rangeBox.setBounds (822, 178, 200, 24);
        rootLabel.setBounds (730, 208, 90, 20);       rootS.setBounds (822, 206, 200, 22);
        transposeLabel.setBounds (730, 236, 90, 20);  transposeS.setBounds (822, 234, 200, 22);
        ccBtn.setBounds (730, 266, 140, 26);          extClkBtn.setBounds (878, 266, 144, 26);
        noteTitle.setBounds (362, 342, 300, 16);
        noteTitle.setText ("DRUM / SLICE / STRETCH NOTE ASSIGNMENT", juce::dontSendNotification);
        for (int i = 0; i < 12; ++i)
        {
            const int col = i / 6, rw = i % 6;
            noteMapLabel[i].setBounds (362 + col * 440, 360 + rw * 19, 90, 18);
            noteMapS[i].setBounds (456 + col * 440, 360 + rw * 19, 330, 18);
        }
    }
}

//==============================================================================
bool ESXEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (Vault::isAudioName (f)) return true;
    return false;
}

void ESXEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    juce::Array<juce::File> audio;
    for (auto& f : files) if (Vault::isAudioName (f)) audio.add (juce::File (f));
    if (audio.isEmpty()) return;

    const auto local = pads.getLocalPoint (this, juce::Point<int> (x, y));
    if (pads.getLocalBounds().contains (local))
    {
        const int part = juce::jlimit (0, 5, local.y / juce::jmax (1, pads.getHeight() / 6)) * 4
                       + juce::jlimit (0, 3, local.x / juce::jmax (1, pads.getWidth() / 4));
        if (part >= NumParts) return;
        const auto type = partTypes[part];
        if (type == Accent || type == AudioIn) return;
        selectPart (part);
        if (type == Synth)    // a dropped sample turns the synth part into PCM+COMB
            if (auto* prm = proc.apvts.getParameter (pid (part, "osc_type"))) prm->setValueNotifyingHost (1.0f);
        if (! proc.loadUserSample (part, audio.getFirst()))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load failed",
                                                    "Could not read " + audio.getFirst().getFileName());
    }
    else
    {
        int n = 0;
        for (auto& f : audio) if (Vault::add (f).existsAsFile()) ++n;
        vaultStatus.setText ("ADDED " + juce::String (n) + " FILE(S)", juce::dontSendNotification);
        if (mode != SampleMode) setMode (SampleMode);
    }
    vaultRescan();
    refreshAll (true);
}
