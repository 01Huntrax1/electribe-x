#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include <memory>
#include <vector>
#include "PluginProcessor.h"

namespace gui
{
using juce::Colour;
inline const Colour bg { 0xff121214 }, panel { 0xff1c1c20 }, panelHi { 0xff2b2b31 },
                    orange { 0xffff7a1a }, amber { 0xffffc060 }, textCol { 0xffd8d8dc }, dim { 0xff80808a }, red { 0xffe0242a };

inline Colour partColour (int p)
{
    static const float hue[6] = { 0.03f, 0.13f, 0.52f, 0.76f, 0.33f, 0.92f };
    return Colour::fromHSV (hue[p / 4], 0.72f, 0.97f - 0.07f * (float) (p % 4), 1.0f);
}

juce::String patternName (int idx);
juce::String noteName (int note);

class ESXLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ESXLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

/** Rotary knob with title, read-out and optional "M" (motion) indicator. Either attached to a parameter or "plain". */
class Knob : public juce::Component
{
public:
    explicit Knob (const juce::String& title, bool withMotion = false);
    void attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId);
    void bindPlain (double lo, double hi, double step, int decimals,
                    std::function<double()> getter, std::function<void (double)> setter);
    void refresh();
    void setMotionActive (bool on) { motionBtn.setToggleState (on, juce::dontSendNotification); }
    void setTitle (const juce::String& t) { titleLabel.setText (t, juce::dontSendNotification); }
    void resized() override;

    juce::Label titleLabel;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::TextButton motionBtn { "M" };
    bool hasMotion;
    std::function<double()> get;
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
    StepRow (ESXProcessor& p, int& selPart, int& selStep, int& bar, bool& accentMode,
             std::function<void (int, bool)> onClick);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    ESXProcessor& proc;
    int& part;
    int& step;
    int& curBar;
    bool& accentMode;
    std::function<void (int, bool)> click;   // (absolute step, rightClick)
};

class SongGrid : public juce::Component
{
public:
    SongGrid (ESXProcessor& p, int& selSong, int& selSlot, int& page, std::function<void()> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    ESXProcessor& proc;
    int& song;
    int& sel;
    int& pageIdx;
    std::function<void()> select;
};

class Lcd : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    juce::String lines[3];
};

/** On-screen ribbon controller: hold to arpeggiate the selected keyboard part. X position sets the gate length. */
class Ribbon : public juce::Component
{
public:
    explicit Ribbon (ESXProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { update (e); proc.arpHeld.store (true); down = true; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override { update (e); }
    void mouseUp (const juce::MouseEvent&) override { proc.arpHeld.store (false); down = false; repaint(); }
private:
    void update (const juce::MouseEvent& e)
    {
        pos = juce::jlimit (0.0f, 1.0f, (float) e.x / (float) juce::jmax (1, getWidth()));
        proc.arpGate.store (0.1f + 0.9f * pos);
        repaint();
    }
    ESXProcessor& proc;
    float pos = 0.5f;
    bool down = false;
};
}

class ESXEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ESXEditor (ESXProcessor&);
    ~ESXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // drag & drop: onto a pad = load into that part, anywhere else = add to the Sound Vault
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // used by the offline snapshot test
    void debugSetMode (int m) { setMode (m); }
    void debugSelectPart (int p) { selectPart (p); }
    void debugTick() { timerCallback(); }

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    enum Mode { PatternMode, PartMode, StepMode, SongMode, SampleMode, GlobalMode, NumModes };

    void timerCallback() override;
    void selectPart (int p);
    void setMode (int m);
    void clickStep (int absStep, bool rightClick);
    void refreshAll (bool force);
    void modifyStep (const std::function<void (esx::StepData&)>& fn);
    esx::Pattern& pattern() { return proc.bank[(size_t) proc.currentPattern.load()]; }
    void showPatternMenu();
    void chooseSample();
    int defaultStepNote (int part, int stepIdx) const;
    void tapTempo();

    template <typename C> C& reg (int mode, C& c) { addAndMakeVisible (c); modeComps[mode].push_back (&c); return c; }

    ESXProcessor& proc;
    gui::ESXLookAndFeel lnf;

    int selPart = 0, selStep = 0, mode = PartMode, curBar = 0;
    int songSel = 0, songSlot = 0, songPage = 0, lastKbNote = 60;
    bool accentMode = false, updatingPart = false;
    std::vector<juce::Component*> modeComps[NumModes];

    // ---- top bar
    juce::TextButton playBtn { "PLAY" }, recBtn { "REC" }, mrecBtn { "MOTION REC" }, mseqBtn { "SMOOTH" },
                     songBtn { "SONG" }, syncBtn { "HOST SYNC" }, tapBtn { "TAP" };
    gui::Knob masterK { "MASTER" }, tubeK { "TUBE GAIN" };
    gui::Lcd lcd;
    juce::TextButton modeBtns[NumModes];

    // ---- pads + steps + ribbon
    gui::PadGrid pads;
    gui::StepRow steps;
    juce::TextButton barBtns[8], accentBtn { "ACCENT" };
    gui::Ribbon ribbon;
    juce::Slider rangeS { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    juce::ComboBox arpPartBox;
    juce::Label arpLabel { {}, "RIBBON / ARP" };

    // ---- PART EDIT
    struct PartKnob { std::unique_ptr<gui::Knob> knob; juce::String key; int motion; };
    std::vector<PartKnob> partKnobs;
    juce::ComboBox ampEgBox, rollTypeBox, fxSelBox, outBox, modTypeBox, modDestBox, fTypeBox;
    juce::TextButton rollBtn { "ROLL" }, reverseBtn { "REVERSE" }, fxSendBtn { "FX SEND" }, accentSwBtn { "ACCENT" },
                     swingSwBtn { "SWING" }, muteBtn { "MUTE" }, soloBtn { "SOLO" }, modSyncBtn { "BPM SYNC" };
    juce::Label ampEgLabel { {}, "AMP EG" }, rollTypeLabel { {}, "ROLL TYPE" }, fxSelLabel { {}, "FX SELECT" }, outLabel { {}, "OUTPUT" },
                modTypeLabel { {}, "TYPE" }, modDestLabel { {}, "DEST" }, fTypeLabel { {}, "TYPE" }, partInfo;

    // ---- synth part (EMX-1 style oscillator)
    juce::ComboBox oscTypeBox;
    gui::Knob tuneK { "TUNE" };
    void updatePartWidgets();
    void applyTheme() {}

    // ---- PATTERN
    gui::Knob tempoK { "TEMPO" }, swingK { "SWING" };
    juce::ComboBox barsBox, beatBox, chainBox;
    juce::Slider lastS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label barsLabel { {}, "LENGTH (BARS)" }, beatLabel { {}, "BEAT" }, lastLabel { {}, "LAST STEP" }, chainLabel { {}, "FX CHAIN" },
                laneInfo;
    juce::TextButton patBtn { "A01" }, prevBtn { "<" }, nextBtn { ">" }, copyBtn { "COPY" }, pasteBtn { "PASTE" },
                     clearBtn { "CLEAR PATTERN" }, randBtn { "RANDOM" }, shiftLBtn { "<< SHIFT" }, shiftRBtn { "SHIFT >>" },
                     clrPartBtn { "CLEAR PART" }, clrLanesBtn { "CLEAR MOTION" };
    juce::TextButton compareBtn { "A/B STORE" }, clrChainBtn { "CLEAR CHAIN" }, psBtn[16];
    juce::Label psInfo;
    std::unique_ptr<esx::Pattern> compareSlot { new esx::Pattern() };
    int compareIdx = -1;
    juce::ComboBox fxTypeBox[esx::NumFx];
    std::unique_ptr<gui::Knob> fxKnob[esx::NumFx][2];
    juce::Label fxLabel[esx::NumFx];

    // ---- STEP EDIT
    juce::Slider noteS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 velS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 gateS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 trigS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label noteLabel { {}, "NOTE" }, velLabel { {}, "VELOCITY" }, gateLabel { {}, "GATE TIME (STEPS)" }, trigLabel { {}, "TRIGGER POSITION" },
                stepInfo;
    juce::TextButton tieBtn { "TIE" }, stepRollBtn { "ROLL" }, stepAccentBtn { "ACCENT" }, stepOnBtn { "STEP ON" };

    // ---- SONG
    juce::ComboBox songBox;
    gui::SongGrid songGrid;
    juce::TextButton songPageBtn[4], songAddBtn { "ADD" }, songInsBtn { "INSERT" }, songDelBtn { "DELETE" }, songClrBtn { "CLEAR SONG" };
    juce::Slider songPatS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 songRepS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label songLabel { {}, "SONG" }, songPatLabel { {}, "PATTERN" }, songRepLabel { {}, "REPEAT" }, songHint;

    // ---- SAMPLE
    juce::ComboBox sampleBox, sliceBox;
    juce::TextButton loadBtn { "LOAD FILE..." }, normBtn { "NORMALIZE" };
    juce::Slider stretchS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label sampleLabel { {}, "SAMPLE" }, sliceLabel { {}, "TIME SLICE" }, stretchLabel { {}, "STRETCH STEP" }, sampleInfo;

    // ---- SOUND VAULT (inside SAMPLE mode)
    struct VaultModel : juce::ListBoxModel
    {
        explicit VaultModel (ESXEditor& e) : ed (e) {}
        int getNumRows() override { return ed.vaultShown.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;
        void selectedRowsChanged (int) override { ed.vaultStatus.setText ({}, juce::dontSendNotification); }
        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { ed.vaultLoad(); }
        ESXEditor& ed;
    };
    void vaultRescan();
    void vaultLoad();
    void vaultAdd();
    void vaultRename();
    void vaultDelete();
    juce::File vaultSelected() const;
    VaultModel vaultModel { *this };
    juce::ListBox vaultList { "vault", nullptr };
    juce::Array<juce::File> vaultAll, vaultShown;
    juce::TextEditor vaultSearch;
    juce::TextButton vaultLoadBtn { "LOAD INTO PART" }, vaultAddBtn { "ADD FILES..." }, vaultRenBtn { "RENAME" }, vaultDelBtn { "DELETE" },
                     vaultOpenBtn { "OPEN FOLDER" }, vaultRescanBtn { "RESCAN" };
    juce::Label vaultTitle { {}, "SOUND VAULT" }, vaultStatus;
    bool vaultDelArmed = false;

    // ---- GLOBAL
    juce::Slider chKb1S { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 chKb2S { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 chDrumS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                 rootS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Slider chSynthS[5], transposeS { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label chSynthLabel[5], transposeLabel { {}, "TRANSPOSE" };
    juce::TextButton ccBtn { "KNOB -> CC" }, extClkBtn { "EXT. MIDI CLOCK" };
    juce::ComboBox scaleBox, rangeBox;
    juce::Label chKb1Label { {}, "KEYBOARD 1 CH" }, chKb2Label { {}, "KEYBOARD 2 CH" }, chDrumLabel { {}, "DRUM CH (0=ALL)" },
                scaleLabel { {}, "ARP SCALE" }, rangeLabel { {}, "ARP RANGE" }, rootLabel { {}, "ARP ROOT" }, noteTitle { {}, "DRUM NOTE ASSIGNMENT" };
    juce::Slider noteMapS[esx::NumParts];
    juce::Label noteMapLabel[esx::NumParts];

    std::vector<std::function<void()>> refreshers;
    std::unique_ptr<esx::Pattern> clipboard { new esx::Pattern() };
    bool clipboardValid = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Random rnd;
    juce::Array<juce::int64> taps;

    // ---- attachments (declared last: destroyed first)
    std::unique_ptr<ComboAtt> oscTypeAtt, ampEgAtt, rollTypeAtt, fxSelAtt, outAtt, modTypeAtt, modDestAtt, fTypeAtt, sampleAtt, sliceAtt;
    std::unique_ptr<ButtonAtt> rollAtt, reverseAtt, fxSendAtt, accentSwAtt, swingSwAtt, muteAtt, soloAtt, modSyncAtt, syncAtt, extClkAtt;
    std::unique_ptr<SliderAtt> stretchAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ESXEditor)
};
