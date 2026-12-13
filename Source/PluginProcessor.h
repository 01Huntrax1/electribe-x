#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <memory>
#include <vector>
#include "Parameters.h"
#include "Pattern.h"
#include "Part.h"
#include "MasterFX.h"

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
    std::atomic<bool> songMode         { false };
    std::atomic<int>  displayStep      { -1 };
    std::atomic<int>  songPosDisplay   { 0 };
    std::atomic<float> meterL { 0.0f }, meterR { 0.0f };
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<float> partFlash[esx::NumParts];

    std::atomic<int> songPattern[esx::NumSongSlots];
    std::atomic<int> songRepeat[esx::NumSongSlots];
    std::atomic<int> songLen { 0 };

    // ---- actions
    void triggerPad (int part, float velocity, bool on);
    void requestPattern (int index);
    void togglePlay();
    void songInsert (int slot);
    void songDelete (int slot);
    void songClear();

    bool loadUserSample (int part, const juce::File& file);
    void selectBuiltinSample (int part, int index);
    juce::String getPartSampleName (int part) const;
    bool partHasUserSample (int part) const { return hasUser[(size_t) part].load(); }

    void loadDemoPattern();

private:
    struct PartPtrs
    {
        std::atomic<float> *level, *pan, *pitch, *start, *cutoff, *reso, *ftype, *attack, *decay, *rev, *loop,
                           *lfoRate, *lfoDepth, *lfoDest, *drive, *crush, *dsend, *rsend, *mute, *solo, *choke;
        std::atomic<float>* motion[esx::NumMotion];
    };

    void parameterChanged (const juce::String& id, float newValue) override;
    void handleMidi (const juce::MidiMessage&);
    void handlePad (int part, float vel, bool on);
    void triggerPart (int p, float vel, int gateSamples);
    void refreshTargets (int p);
    void onStep();
    void patternWrap();
    void startClock (bool followHost, double hostStepPos);
    void resyncClock (double hostStepPos);
    void recordStep (int part, int vel);
    double swingOffset (int64_t n) const { return (n & 1) ? (2.0 * swing - 1.0) : 0.0; }
    void updateStepRate();

    // samples
    std::vector<std::unique_ptr<esx::Sample>> builtin;
    std::vector<std::unique_ptr<esx::Sample>> userSamples;
    juce::CriticalSection userLock;
    std::atomic<const esx::Sample*> activeSample[esx::NumParts];
    std::array<std::atomic<bool>, esx::NumParts> hasUser;
    juce::String userName[esx::NumParts], userPath[esx::NumParts];

    // params
    PartPtrs ptrs[esx::NumParts];
    juce::NormalisableRange<float> motionRange[esx::NumMotion];
    std::atomic<float> lastNorm[esx::NumParts][esx::NumMotion];
    std::atomic<float> *tempoP, *swingP, *masterP, *hostSyncP, *dlyTimeP, *dlyFbP, *dlyRetP,
                       *rvbSizeP, *rvbDampP, *rvbRetP, *eqLowP, *eqMidP, *eqHighP, *compP, *driveP;

    // engine
    double sr = 44100.0;
    esx::Part parts[esx::NumParts];
    float target[esx::NumParts][esx::NumMotion] = {};
    int partStep[esx::NumParts] = {};
    bool audible[esx::NumParts] = {};
    int chokeCache[esx::NumParts] = {};
    float smCoef = 0.01f;
    juce::AudioBuffer<float> delayBus, rvbBus;
    esx::MasterFX master;
    juce::Random rng;

    // pad events from the GUI
    struct PadEvent { int part; float vel; bool on; };
    juce::AbstractFifo padFifo { 64 };
    PadEvent padEvents[64];

    // clock
    bool wasRunning = false, followingHost = false;
    double stepPos = 0.0, nextEventPos = 0.0, stepsPerSample = 0.0, stepLenSamples = 6000.0, swing = 0.5, bpm = 120.0;
    int64_t linCount = 0;
    int stepInPattern = 0, lastTrigStep = 0;
    double lastTrigPos = 0.0;
    int songPos = 0, songRepeatCounter = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ESXProcessor)
};
