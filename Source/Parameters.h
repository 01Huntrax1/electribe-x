#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SampleBank.h"

namespace esx
{
constexpr int NumParts = 16;
constexpr int NumSteps = 16;
constexpr int NumPatterns = 64;
constexpr int NumSongSlots = 64;

/** Parameters that can be recorded as motion sequences (one value per step). */
enum Motion { MLevel, MPan, MPitch, MCutoff, MReso, MDecay, MDelaySend, MReverbSend, NumMotion };

inline const char* const motionKeys[NumMotion]  = { "level", "pan", "pitch", "cutoff", "reso", "decay", "dsend", "rsend" };
inline const char* const motionNames[NumMotion] = { "Level", "Pan", "Pitch", "Cutoff", "Reso", "Decay", "Delay", "Reverb" };

inline juce::String pid (int part, const juce::String& key) { return "p" + juce::String (part + 1) + "_" + key; }

inline const juce::StringArray filterTypes { "Off", "LPF", "HPF", "BPF" };
inline const juce::StringArray lfoDests    { "Off", "Pitch", "Cutoff", "Pan", "Level" };
inline const juce::StringArray chokeGroups { "Off", "A", "B", "C", "D" };
inline const juce::StringArray delayTimes  { "1/16", "1/8", "1/8.", "1/4", "1/4.", "1/2" };
inline constexpr float delayBeats[6]       = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
inline const juce::StringArray resolutions { "1/8", "1/16", "1/32" };
inline constexpr float resolutionStepsPerBeat[3] = { 2.0f, 4.0f, 8.0f };

/** Decay value (ms) at or above which the sample plays to its end. */
constexpr float decayInfinite = 3999.0f;

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto F = [&] (const String& id, const String& name, float lo, float hi, float def, float skew = 1.0f,
                  int dec = 2, const String& unit = {})
    {
        auto attrs = AudioParameterFloatAttributes().withStringFromValueFunction (
            [dec, unit] (float v, int) { return String (v, dec) + unit; });
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                          NormalisableRange<float> (lo, hi, 0.0f, skew), def, attrs));
    };
    auto B = [&] (const String& id, const String& name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto C = [&] (const String& id, const String& name, const StringArray& choices, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, choices, def));
    };

    // ---- global
    F ("tempo",  "Tempo", 40.0f, 240.0f, 120.0f, 1.0f, 1, " BPM");
    F ("swing",  "Swing", 50.0f, 75.0f, 50.0f, 1.0f, 0, " %");
    F ("master", "Master", 0.0f, 1.25f, 0.75f);
    B ("hostsync", "Host Sync", true);

    C ("dly_time", "Delay Time", delayTimes, 2);
    F ("dly_fb",   "Delay Feedback", 0.0f, 0.95f, 0.4f);
    F ("dly_ret",  "Delay Return", 0.0f, 1.0f, 0.5f);
    F ("rvb_size", "Reverb Size", 0.0f, 1.0f, 0.55f);
    F ("rvb_damp", "Reverb Damp", 0.0f, 1.0f, 0.5f);
    F ("rvb_ret",  "Reverb Return", 0.0f, 1.0f, 0.5f);
    F ("eq_low",   "EQ Low", -12.0f, 12.0f, 0.0f, 1.0f, 1, " dB");
    F ("eq_mid",   "EQ Mid", -12.0f, 12.0f, 0.0f, 1.0f, 1, " dB");
    F ("eq_high",  "EQ High", -12.0f, 12.0f, 0.0f, 1.0f, 1, " dB");
    F ("comp",     "Compressor", 0.0f, 1.0f, 0.3f);
    F ("mdrive",   "Master Drive", 0.0f, 1.0f, 0.0f);

    // ---- parts
    constexpr int defChoke[NumParts] = { 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    for (int p = 0; p < NumParts; ++p)
    {
        const String n = "P" + String (p + 1) + " ";
        C (pid (p, "sample"), n + "Sample", SampleBank::names(), SampleBank::defaultSample[p]);
        F (pid (p, "level"),  n + "Level", 0.0f, 1.25f, 0.42f);
        F (pid (p, "pan"),    n + "Pan", -1.0f, 1.0f, 0.0f);
        F (pid (p, "pitch"),  n + "Pitch", -24.0f, 24.0f, 0.0f, 1.0f, 1, " st");
        F (pid (p, "start"),  n + "Start", 0.0f, 0.9f, 0.0f);
        F (pid (p, "cutoff"), n + "Cutoff", 20.0f, 20000.0f, 20000.0f, 0.3f, 0, " Hz");
        F (pid (p, "reso"),   n + "Resonance", 0.0f, 1.0f, 0.1f);
        C (pid (p, "ftype"),  n + "Filter Type", filterTypes, 0);
        F (pid (p, "attack"), n + "Attack", 0.0f, 500.0f, 0.0f, 0.4f, 0, " ms");
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (p, "decay"), 1 }, n + "Decay",
            NormalisableRange<float> (5.0f, 4000.0f, 0.0f, 0.35f), 4000.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return v >= decayInfinite ? String ("FULL") : String ((int) v) + " ms"; })));
        B (pid (p, "rev"),    n + "Reverse", false);
        B (pid (p, "loop"),   n + "Loop", false);
        F (pid (p, "lfo_rate"),  n + "LFO Rate", 0.05f, 20.0f, 2.0f, 0.4f, 2, " Hz");
        F (pid (p, "lfo_depth"), n + "LFO Depth", 0.0f, 1.0f, 0.0f);
        C (pid (p, "lfo_dest"),  n + "LFO Dest", lfoDests, 0);
        F (pid (p, "drive"),  n + "Drive", 0.0f, 1.0f, 0.0f);
        F (pid (p, "crush"),  n + "Crush", 0.0f, 1.0f, 0.0f);
        F (pid (p, "dsend"),  n + "Delay Send", 0.0f, 1.0f, p == 15 ? 0.4f : 0.0f);
        F (pid (p, "rsend"),  n + "Reverb Send", 0.0f, 1.0f, p == 3 ? 0.35f : (p == 2 ? 0.2f : 0.0f));
        B (pid (p, "mute"),   n + "Mute", false);
        B (pid (p, "solo"),   n + "Solo", false);
        C (pid (p, "choke"),  n + "Choke Group", chokeGroups, defChoke[p]);
    }
    return layout;
}
}
