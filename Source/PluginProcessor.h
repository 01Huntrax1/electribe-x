#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <memory>
#include <vector>
#include "Parameters.h"
#include "Pattern.h"
#include "Part.h"
#include "Fx.h"

class ESXProcessor : public juce::AudioProcessor,
                     private juce::AudioProcessorValueTreeState::Listener
{
public:
    ESXProcessor();
    ~ESXProcessor() override;

    // ---- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;
    const juce::String getName() const override { return "Electribe X"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- shared state (GUI <-> audio)
    juce::AudioProcessorValueTreeState apvts;
    std::unique_ptr<esx::Pattern[]> bank;

    std::atomic<int>  currentPattern   { 0 };
    std::atomic<int>  requestedPattern { -1 };
    std::atomic<bool> internalPlay     { false };
    std::atomic<bool> isPlaying        { false };
    std::atomic<bool> recording        { false };
    std::atomic<bool> motionRec        { false };
    std::atomic<bool> motionTrigHold   { false };   // MOTION SEQ mode used for newly recorded lanes
    std::atomic<bool> songMode         { false };
    std::atomic<int>  currentSong      { 0 };
    std::atomic<int>  displayStep      { -1 };      // step inside the pattern (0..127)
    std::atomic<int>  songPosDisplay   { 0 };
    std::atomic<float> meterL { 0.0f }, meterR { 0.0f };
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<float> partFlash[esx::NumParts];

    // songs: up to 256 positions each
    std::atomic<int> songPattern[esx::NumSongs][esx::SongLen];
    std::atomic<int> songRepeat[esx::NumSongs][esx::SongLen];
    std::atomic<int> songLen[esx::NumSongs];

    // MIDI configuration
    std::atomic<int> noteMap[esx::NumParts];
    std::atomic<int> midiChKb1 { 1 }, midiChKb2 { 2 }, midiChDrum { 10 };   // drum channel 0 = omni
    std::atomic<int> midiChSynth[5];                                          // synth 1-5, default channels 3-7
    std::atomic<bool> midiCcEnabled { true };    // knob -> CC (see ccForParam) on the part's channel
    static int ccForParam (int mparam) { return 16 + mparam; }                // CC 16..28
    std::atomic<int> transpose { 0 };            // -24..+24 semitones for keyboard / synth parts

    // pattern set (16 step keys -> pattern) and chain play queue
    std::atomic<int> patternSet[16];             // pattern index or -1
    void chainAppend (int pattern);
    void chainClear();
    int chainLength() const { return chainCount.load(); }

    // arpeggiator (keyboard parts, driven by the on-screen ribbon)
    std::atomic<bool>  arpHeld  { false };
    std::atomic<int>   arpPart  { 12 };     // 12/13 keyboard, 16..20 synth
    std::atomic<int>   arpScale { 1 };
    std::atomic<int>   arpRange { 2 };      // octaves 1..3
    std::atomic<float> arpGate  { 0.6f };   // 0..1 of a 1/16 note
    std::atomic<int>   arpRoot  { 60 };

    // ---- actions
    void triggerPad (int part, float velocity, bool on, int note = -1);
    void requestPattern (int index);
    void togglePlay();
    void songInsert (int song, int slot, int pattern);
    void songDelete (int song, int slot);
    void songClear (int song);
    void recordFxMotion (int fx, int ab, int value);

    bool loadUserSample (int part, const juce::File& file);
    void selectBuiltinSample (int part, int index);
    void normaliseSample (int part);
    juce::String getPartSampleName (int part) const;
    bool partHasUserSample (int part) const { return hasUser[(size_t) part].load(); }
    float getPartSampleSeconds (int part) const;

    void loadDemoPattern();

private:
    struct PartPtrs
    {
        std::atomic<float>* m[esx::NumMParams];
        std::atomic<float> *ampEg, *roll, *rollType, *fxSel, *fxSend, *reverse, *out, *accentSw, *swingSw, *mute, *solo,
                           *modType, *modDest, *modSync, *fType, *stretchStep, *sliceN, *oscType, *tune;
    };

    void parameterChanged (const juce::String& id, float newValue) override;
    void handleMidi (const juce::MidiMessage&);
    void handlePad (int part, float vel, bool on, int note);
    void firePart (int p, float vel, int gateSamples, int note, bool tie, int step);
    void refreshTargets (int p);
    void onStep();
    void patternWrap();
    void startClock (bool followHost, double hostStepPos);
    void resyncClock (double hostStepPos);
    void recordStep (int part, int vel, int note);
    void updateStepRate();
    void applyLanes (int step);
    void arpTick (double stepLen);
    void handleCc (int channel, int cc, int value);
    void handleRealtime (const juce::MidiMessage&);

    // samples
    std::vector<std::unique_ptr<esx::Sample>> builtin;
    std::vector<std::unique_ptr<esx::Sample>> userSamples;
    juce::CriticalSection userLock;
    std::atomic<const esx::Sample*> activeSample[esx::NumParts];
    std::array<std::atomic<bool>, esx::NumParts> hasUser;
    juce::String userName[esx::NumParts], userPath[esx::NumParts];

    // params
    PartPtrs ptrs[esx::NumParts];
    std::atomic<float> *hostSyncP, *masterP, *tubeP, *extClockP;
    std::atomic<float> lastNorm[esx::NumParts][esx::NumMParams];

    // engine
    double sr = 44100.0;
    esx::Part parts[esx::NumParts];
    float target[esx::NumParts][esx::NumMParams] = {};
    float laneVal[esx::NumParts][esx::NumMParams] = {};
    int laneKind[esx::NumParts][esx::NumMParams] = {};     // 0 none, 1 smooth, 2 trig hold
    float fxLaneVal[esx::NumFx][2] = {};
    bool fxLaneOn[esx::NumFx][2] = {};
    int partStep[esx::NumParts] = {};
    bool audible[esx::NumParts] = {};
    float smCoef = 0.01f;
    juce::AudioBuffer<float> fxBus[esx::NumFx], inBuf;
    esx::FxUnit fx[esx::NumFx];
    juce::Random rng;
    float tubeState = 0.0f;
    double arpTimer = 0.0;
    int arpIndex = 0;

    // pad events from the GUI
    struct PadEvent { int part; float vel; bool on; int note; };
    juce::AbstractFifo padFifo { 64 };
    PadEvent padEvents[64];

    // chain play queue + external MIDI clock
    std::atomic<int> chainCount { 0 };
    std::atomic<int> chainQueue[32];
    int chainRead = 0;
    int lastDrumPart = 0;
    bool extRunning = false;
    double extSamplesSinceTick = 0.0, extTickPeriod = 0.0;
    int extTickCount = 0;
    bool extStartPending = false;
    double extBpmEstimate = 120.0;

    // clock
    bool wasRunning = false;
    double stepPos = 0.0, nextEventPos = 0.0, stepsPerSample = 0.0, stepLenSamples = 6000.0, bpm = 120.0;
    int64_t linCount = 0;
    int stepInPattern = 0, lastTrigStep = 0;
    double lastTrigPos = 0.0;
    int songPos = 0, songRepeatCounter = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ESXProcessor)
};
