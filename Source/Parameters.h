#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include "SampleBank.h"

namespace esx
{
constexpr int NumParts = 22;      // 16 ESX-1 parts + 5 EMX-1 style synth parts + synth accent
constexpr int MaxSteps = 128;      // 8 bars x 16 steps
constexpr int NumPatterns = 256;   // A01 - D64
constexpr int NumSongs = 64;
constexpr int SongLen = 256;
constexpr int NumLanes = 24;       // motion sequences per pattern
constexpr int NumFx = 3;
constexpr int FxLanePart = 30;     // lane "part" id used for effect-edit motion

/** Part layout of the ESX-1. 6A/6B and 7A/7B are mutually exclusive pairs. */
enum PartType { Drum, Slice, Stretch, Keyboard, Accent, AudioIn, Synth };
inline constexpr PartType partTypes[NumParts] = { Drum, Drum, Drum, Drum, Drum, Drum, Drum, Drum, Drum,
                                                  Slice, Stretch, Stretch, Keyboard, Keyboard, Accent, AudioIn,
                                                  Synth, Synth, Synth, Synth, Synth, Accent };
inline const char* const partNames[NumParts] = { "DRUM 1", "DRUM 2", "DRUM 3", "DRUM 4", "DRUM 5", "DRUM 6A", "DRUM 6B",
                                                 "DRUM 7A", "DRUM 7B", "SLICE", "STRETCH 1", "STRETCH 2",
                                                 "KEYBOARD 1", "KEYBOARD 2", "ACCENT", "AUDIO IN",
                                                 "SYNTH 1", "SYNTH 2", "SYNTH 3", "SYNTH 4", "SYNTH 5", "SYN ACCENT" };
constexpr int accentPart = 14, audioInPart = 15, firstSynthPart = 16, synthAccentPart = 21;
inline constexpr bool isNotePart (int p) { return partTypes[p] == Keyboard || partTypes[p] == Synth; }   // pitched, legato/glide, gate by default
/** Exclusive pairs: triggering one silences its partner. */
inline constexpr int exclusivePartner[NumParts] = { -1, -1, -1, -1, -1, 6, 5, 8, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
inline constexpr int defaultNote[NumParts] = { 36, 38, 40, 41, 43, 45, 47, 48, 50, 11, 9, 10, 60, 60, 0, 12, 60, 60, 60, 60, 60, 0 };

/** Part parameters that can be recorded as motion sequences. Values use the hardware's 0..127 / -63..63 scale. */
enum MParam { MPitch, MEgTime, MPan, MLevel, MStart, MModSpeed, MModDepth, MCutoff, MReso, MEgInt, MEdit1, MEdit2, MDrive, NumMParams };
inline const char* const mKeys[NumMParams]  = { "pitch", "egtime", "pan", "level", "start", "mod_speed", "mod_depth", "cutoff", "reso", "eg_int", "edit1", "edit2", "drive" };
inline const char* const mNames[NumMParams] = { "PITCH", "EG TIME", "PAN", "LEVEL", "START", "SPEED", "DEPTH", "CUTOFF", "RESO", "EG INT", "EDIT 1", "EDIT 2", "DRIVE" };
inline constexpr float mLo[NumMParams]  = { -63, 0, -63, 0, 0, 0, -63, 0, 0, -63, 0, 0, 0 };
inline constexpr float mHi[NumMParams]  = {  63, 127, 63, 127, 127, 127, 63, 127, 127, 63, 127, 127, 127 };
inline constexpr float mDef[NumMParams] = {   0, 64, 0, 100, 0, 64, 0, 127, 0, 0, 64, 64, 0 };

inline juce::String pid (int part, const juce::String& key) { return "p" + juce::String (part + 1) + "_" + key; }

inline const juce::StringArray ampEgModes { "Decay", "Non-decay" };
inline const juce::StringArray rollTypes  { "2", "3", "4" };
inline const juce::StringArray fxSelects  { "FX1", "FX2", "FX3" };
inline const juce::StringArray outBuses   { "Main", "Indiv 3", "Indiv 4" };
inline const juce::StringArray modTypes   { "Saw", "Squ", "Tri", "S&H", "EG" };
inline const juce::StringArray modDests   { "Pitch", "Cutoff", "Amp", "Pan", "Edit1", "Edit2" };
inline const juce::StringArray oscTypes   { "Wave Form", "Dual OSC", "Chord", "Unison", "Ring Mod", "OSC Sync", "Cross Mod",
                                            "VPM", "Wave Shape", "Additive", "Comb", "Formant", "Noise", "PCM+Comb" };
inline const juce::StringArray filterTypes { "LPF", "HPF", "BPF", "BPF+" };
inline const juce::StringArray sliceCounts { "16", "32", "12", "24" };
inline constexpr int sliceCountValues[4] = { 16, 32, 12, 24 };
inline const juce::StringArray beatNames  { "16", "32", "8Tri", "16Tri" };
inline constexpr float beatStepsPerBeat[4] = { 4.0f, 8.0f, 3.0f, 6.0f };

inline const juce::StringArray fxTypeNames {
    "CHO/FLG", "PHASER", "RING MOD", "COMPRESSOR", "DECIMATOR", "EQ", "LPF", "HPF",
    "REVERB", "MOD DELAY", "GRAIN SHIFTER", "TALKING MOD", "PITCH SHIFTER", "DISTORTION", "BPM SYNC DELAY", "SHORT DELAY" };
inline const char* const fxParamA[16] = { "SPEED", "SPEED", "OSC FREQ", "SENS", "FREQ", "LOW", "CUTOFF", "CUTOFF",
                                          "TIME", "TIME", "SPEED", "FORMANT", "PITCH", "GAIN", "TIME", "TIME" };
inline const char* const fxParamB[16] = { "DEPTH", "DEPTH", "BALANCE", "ATTACK", "BIT", "HIGH", "RESO", "RESO",
                                          "LEVEL", "DEPTH", "BALANCE", "OFFSET", "BALANCE", "LEVEL", "DEPTH", "DEPTH" };
inline const juce::StringArray fxChains { "FX1 FX2 FX3 PARALLEL", "FX1>FX2>FX3", "FX1>FX2 + FX3", "FX1 + FX2>FX3" };

inline const juce::StringArray arpScales {
    "Chromatic", "Ionian", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian", "Locrian", "Major Blues", "Minor Blues",
    "Diminish", "Comb. Diminish", "Major Pentatonic", "Minor Pentatonic", "Raga Bhairav", "Raga Gamanasrama", "Raga Todi",
    "Spanish", "Gypsy", "Arabian", "Egyptian", "Hawaiian", "Bali Pelog", "Miyakobushi", "Ryukyu", "Wholetone",
    "m3rd", "M3rd", "4th", "5th", "Octave" };

// ---- unit conversions (hardware 0..127 -> physical)
inline float egTimeSeconds (float v) { return 0.02f * std::pow (250.0f, v / 127.0f); }
inline float cutoffHz (float v)      { return 20.0f * std::pow (1000.0f, v / 127.0f); }
inline float modRateHz (float v)     { return 0.05f * std::pow (600.0f, v / 127.0f); }
inline constexpr float modSyncBeats[10] = { 32, 16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f, 0.0625f };
inline float modSyncBeatsFor (float v)   { return modSyncBeats[juce::jlimit (0, 9, (int) (v * 10.0f / 128.0f))]; }
inline constexpr float syncDelayBeatValues[8] = { 0.0625f, 0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 2.0f, 4.0f };
inline float syncDelayBeatsFor (float v) { return syncDelayBeatValues[juce::jlimit (0, 7, (int) (v * 8.0f / 128.0f))]; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto F = [&] (const String& id, const String& name, float lo, float hi, float def, const String& unit = {})
    {
        auto attrs = AudioParameterFloatAttributes().withStringFromValueFunction (
            [unit] (float v, int) { return String ((int) std::round (v)) + unit; });
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                          NormalisableRange<float> (lo, hi, 1.0f), def, attrs));
    };
    auto B = [&] (const String& id, const String& name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto C = [&] (const String& id, const String& name, const StringArray& choices, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, choices, def));
    };

    B ("hostsync", "Host Sync", true);
    B ("extclock", "External MIDI Clock", false);
    F ("master", "Master Volume", 0.0f, 127.0f, 100.0f);
    F ("tube", "Tube Gain", 0.0f, 127.0f, 30.0f);

    constexpr int defFxSel[NumParts]  = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0 };
    constexpr bool defFxSend[NumParts] = { false, false, true, true, false, false, false, false, false,
                                           false, false, false, false, true, false, false,
                                           false, false, false, false, false, false };

    for (int p = 0; p < NumParts; ++p)
    {
        const String n = String (partNames[p]) + " ";
        C (pid (p, "sample"), n + "Sample", SampleBank::names(), SampleBank::defaultSample[p]);

        for (int m = 0; m < NumMParams; ++m)
            F (pid (p, mKeys[m]), n + mNames[m], mLo[m], mHi[m], mDef[m]);

        C (pid (p, "amp_eg"),   n + "Amp EG", ampEgModes, partTypes[p] == Drum ? 0 : 1);
        B (pid (p, "roll"),     n + "Roll", false);
        C (pid (p, "roll_type"), n + "Roll Type", rollTypes, 0);
        C (pid (p, "fx_sel"),   n + "FX Select", fxSelects, defFxSel[p]);
        B (pid (p, "fx_send"),  n + "FX Send", defFxSend[p]);
        B (pid (p, "reverse"),  n + "Reverse", false);
        C (pid (p, "out"),      n + "Output Bus", outBuses, 0);
        B (pid (p, "accent_sw"), n + "Accent", true);
        B (pid (p, "swing_sw"),  n + "Swing", true);
        B (pid (p, "mute"),     n + "Mute", false);
        B (pid (p, "solo"),     n + "Solo", false);
        C (pid (p, "mod_type"), n + "Mod Type", modTypes, 2);
        C (pid (p, "mod_dest"), n + "Mod Dest", modDests, 1);
        B (pid (p, "mod_sync"), n + "Mod BPM Sync", false);
        C (pid (p, "f_type"),   n + "Filter Type", filterTypes, 0);
        F (pid (p, "stretch_step"), n + "Stretch Step", 1.0f, 128.0f, 16.0f);
        C (pid (p, "slice_n"),  n + "Time Slice", sliceCounts, 0);
        C (pid (p, "osc_type"), n + "Osc Type", oscTypes, 0);
        F (pid (p, "tune"),     n + "Tune", -50.0f, 50.0f, 0.0f);
    }
    return layout;
}
}
