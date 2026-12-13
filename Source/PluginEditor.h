#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <memory>
#include <vector>
#include "PluginProcessor.h"

namespace gui
{
using juce::Colour;
inline const Colour bg { 0xff131315 }, panel { 0xff1d1d21 }, panelHi { 0xff2c2c32 },
                    orange { 0xffff7a1a }, amber { 0xffffc060 }, textCol { 0xffd8d8dc }, dim { 0xff80808a };

inline Colour partColour (int p)
{
    static const float hue[4] = { 0.03f, 0.13f, 0.52f, 0.76f };
    return Colour::fromHSV (hue[p / 4], 0.72f, 0.97f - 0.07f * (float) (p % 4), 1.0f);
}

class ESXLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ESXLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

/** Rotary knob with title, value read-out and an optional "M" (motion) indicator button. */
class Knob : public juce::Component
{
public:
    explicit Knob (const juce::String& title, bool withMotion = false);
    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId);
    void setMotionActive (bool on) { motionBtn.setToggleState (on, juce::dontSendNotification); }
    void resized() override;

    juce::Label titleLabel;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::TextButton motionBtn { "M" };
    bool hasMotion;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class PadGrid : public juce::Component
{
public:
    PadGrid (ESXProcessor& p, int& selPart, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    int partAt (juce::Point<int>) const;
    ESXProcessor& proc;
    int& sel;
    std::function<void (int)> select;
    int pressed = -1;
};

class StepRow : public juce::Component
{
public:
    StepRow (ESXProcessor& p, int& selPart, int& selStep, bool& activeMode, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    ESXProcessor& proc;
    int& part;
    int& step;
    bool& activeMode;
    std::function<void (int)> select;
};

class SongGrid : public juce::Component
{
public:
    SongGrid (ESXProcessor& p, int& selSlot, std::function<void()> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    ESXProcessor& proc;
    int& sel;
    std::function<void()> select;
};

class Lcd : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    juce::String lines[3];
};
}

class ESXEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ESXEditor (ESXProcessor&);
    ~ESXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void selectPart (int p);
    void setPage (int newPage);
    void selectStep (int s);
    void refreshStepControls (bool force);
    void refreshSongControls();
    void modifyStep (const std::function<void (esx::StepData&)>& fn);
    esx::Pattern& pattern() { return proc.bank[(size_t) proc.currentPattern.load()]; }
    static juce::String patternName (int idx);
    void showPatternMenu();
    void chooseSample();

    ESXProcessor& proc;
    gui::ESXLookAndFeel lnf;

    int selPart = 0, selStep = 0, page = 0, songSel = 0;
    bool activeMode = false;
    bool updatingPart = false;

    // ---- top bar
    juce::TextButton playBtn { "PLAY" }, recBtn { "REC" }, motionRecBtn { "MOTION REC" }, songBtn { "SONG" }, syncBtn { "HOST SYNC" };
    gui::Knob tempoK { "TEMPO" }, swingK { "SWING" }, masterK { "MASTER" };
    gui::Lcd lcd;

    // ---- pads + steps
    gui::PadGrid pads;
    gui::StepRow steps;

    // ---- page switch
    juce::TextButton pagePartBtn { "PART" }, pageFxBtn { "FX" }, pageSongBtn { "SONG" };

    // ---- part page
    juce::ComboBox sampleBox, ftypeBox, lfoDestBox, chokeBox;
    juce::TextButton loadBtn { "LOAD..." }, revBtn { "REVERSE" }, loopBtn { "LOOP" }, muteBtn { "MUTE" }, soloBtn { "SOLO" };
    juce::Label userLabel, ftypeLabel { {}, "FILTER" }, lfoLabel { {}, "LFO DEST" }, chokeLabel { {}, "CHOKE" };
    struct PartKnob { std::unique_ptr<gui::Knob> knob; juce::String key; int motion; };
    std::vector<PartKnob> partKnobs;

    // ---- fx page
    juce::ComboBox dlyTimeBox;
    juce::Label dlyTimeLabel { {}, "DELAY TIME" };
    std::vector<std::unique_ptr<gui::Knob>> fxKnobs;

    // ---- song page
    gui::SongGrid songGrid;
    juce::Slider songPatSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 songRepSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label songPatLabel { {}, "PATTERN" }, songRepLabel { {}, "REPEAT" }, songHint;
    juce::TextButton songAddBtn { "ADD" }, songInsBtn { "INSERT" }, songDelBtn { "DELETE" }, songClrBtn { "CLEAR ALL" };

    // ---- step edit + pattern controls
    juce::TextButton stepModeBtn { "STEP" }, activeModeBtn { "ACTIVE STEP" }, rollBtn { "ROLL" };
    juce::Slider velS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 gateS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 probS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 lastS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label stepLabel, velLabel { {}, "VEL" }, gateLabel { {}, "GATE" }, probLabel { {}, "PROB" }, lastLabel { {}, "LAST STEP" };
    juce::TextButton patBtn { "A01" }, prevBtn { "<" }, nextBtn { ">" }, copyBtn { "COPY" }, pasteBtn { "PASTE" },
                     clearBtn { "CLEAR" }, randBtn { "RANDOM" }, clrPartBtn { "CLR PART" }, clrMotionBtn { "CLR MOTION" };
    juce::ComboBox resBox;
    juce::Label resLabel { {}, "RES" };
    std::unique_ptr<esx::Pattern> clipboard { new esx::Pattern() };
    bool clipboardValid = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Random rnd;

    // ---- attachments (declared last: destroyed first)
    std::unique_ptr<SliderAtt> dummySliderAtt;
    std::unique_ptr<ComboAtt> sampleAtt, ftypeAtt, lfoDestAtt, chokeAtt, dlyTimeAtt;
    std::unique_ptr<ButtonAtt> revAtt, loopAtt, muteAtt, soloAtt, syncAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ESXEditor)
};
