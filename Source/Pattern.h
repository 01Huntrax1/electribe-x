#pragma once
#include <atomic>
#include <cstdint>
#include "Parameters.h"

namespace esx
{
/**
 * One sequencer step packed into 32 bits so the GUI and audio threads can share it lock-free.
 * bit 0 on | 1 roll | 2 tie | 3-9 note | 10-16 velocity | 17-26 gate (quarter steps, 0 = default) | 27-31 trigger offset (1/24 step)
 */
struct StepData
{
    bool on = false, roll = false, tie = false;
    int note = 60;
    int vel = 100;
    int gate = 0;   // 0 = default, else 1..512 quarter steps (0.25 .. 128 steps)
    int trig = 0;   // 0..23 ticks of 1/24 step
};

inline uint32_t packStep (const StepData& s)
{
    return (s.on ? 1u : 0u) | (s.roll ? 2u : 0u) | (s.tie ? 4u : 0u)
         | ((uint32_t) juce::jlimit (0, 127, s.note) << 3)
         | ((uint32_t) juce::jlimit (1, 127, s.vel) << 10)
         | ((uint32_t) juce::jlimit (0, 512, s.gate) << 17)
         | ((uint32_t) juce::jlimit (0, 23, s.trig) << 27);
}

inline StepData unpackStep (uint32_t v)
{
    StepData s;
    s.on = (v & 1u) != 0;
    s.roll = (v & 2u) != 0;
    s.tie = (v & 4u) != 0;
    s.note = (int) ((v >> 3) & 127u);
    s.vel = (int) ((v >> 10) & 127u); if (s.vel == 0) s.vel = 100;
    s.gate = (int) ((v >> 17) & 1023u);
    s.trig = (int) ((v >> 27) & 31u);
    return s;
}

struct PartPattern
{
    std::atomic<uint32_t> steps[MaxSteps];

    PartPattern() { clear(); }
    void clear() { for (auto& s : steps) s.store (0); }
    void copyFrom (const PartPattern& o) { for (int i = 0; i < MaxSteps; ++i) steps[i].store (o.steps[i].load()); }
    bool isEmpty() const { for (auto& s : steps) if (s.load() != 0) return false; return true; }
};

/** One motion sequence: a part parameter (or an effect-edit knob) recorded per step, normalised 0..1. */
struct Lane
{
    std::atomic<int> part { -1 };      // -1 = unused, 0..15 = part, FxLanePart = effect edit
    std::atomic<int> param { 0 };      // MParam, or fx*2 + (0=A, 1=B) for effect lanes
    std::atomic<bool> trigHold { false };
    std::atomic<float> v[MaxSteps];

    Lane() { clear(); }
    void clear() { part.store (-1); param.store (0); trigHold.store (false); for (auto& x : v) x.store (0.5f); }
    void copyFrom (const Lane& o)
    {
        part.store (o.part.load()); param.store (o.param.load()); trigHold.store (o.trigHold.load());
        for (int i = 0; i < MaxSteps; ++i) v[i].store (o.v[i].load());
    }
};

inline constexpr int defaultFxType[NumFx] = { 8, 14, 0 };
inline constexpr int defaultFxA[NumFx]    = { 70, 80, 40 };
inline constexpr int defaultFxB[NumFx]    = { 60, 60, 60 };

struct Pattern
{
    PartPattern parts[NumParts];
    Lane lanes[NumLanes];
    std::atomic<uint32_t> accent[4];        // 128 accent bits (drum accent part)
    std::atomic<uint32_t> synAccent[4];     // 128 accent bits (synth accent part)
    std::atomic<int> tempoX10 { 1200 };     // 20.0 .. 300.0
    std::atomic<int> swing { 50 };          // 50 .. 75 %
    std::atomic<int> bars { 1 };            // 1..8
    std::atomic<int> beat { 0 };            // index into beatNames
    std::atomic<int> lastStep { 16 };       // 1..16 (inside the final bar)
    std::atomic<int> fxType[NumFx], fxA[NumFx], fxB[NumFx];
    std::atomic<int> fxChain { 0 };

    Pattern() { clear(); }

    int totalSteps() const { return (juce::jlimit (1, 8, bars.load()) - 1) * 16 + juce::jlimit (1, 16, lastStep.load()); }
    bool isTriplet() const { return beat.load() >= 2; }

    bool accented (int step) const { return (accent[step >> 5].load() >> (step & 31)) & 1u; }
    bool synthAccented (int step) const { return (synAccent[step >> 5].load() >> (step & 31)) & 1u; }
    void setSynthAccent (int step, bool on)
    {
        if (on) synAccent[step >> 5].fetch_or (1u << (step & 31));
        else    synAccent[step >> 5].fetch_and (~(1u << (step & 31)));
    }
    void setAccent (int step, bool on)
    {
        if (on) accent[step >> 5].fetch_or (1u << (step & 31));
        else    accent[step >> 5].fetch_and (~(1u << (step & 31)));
    }

    void clear()
    {
        for (auto& p : parts) p.clear();
        for (auto& l : lanes) l.clear();
        for (auto& a : accent) a.store (0);
        for (auto& a : synAccent) a.store (0);
        tempoX10.store (1200); swing.store (50); bars.store (1); beat.store (0); lastStep.store (16);
        for (int i = 0; i < NumFx; ++i) { fxType[i].store (defaultFxType[i]); fxA[i].store (defaultFxA[i]); fxB[i].store (defaultFxB[i]); }
        fxChain.store (0);
    }

    void copyFrom (const Pattern& o)
    {
        for (int i = 0; i < NumParts; ++i) parts[i].copyFrom (o.parts[i]);
        for (int i = 0; i < NumLanes; ++i) lanes[i].copyFrom (o.lanes[i]);
        for (int i = 0; i < 4; ++i) { accent[i].store (o.accent[i].load()); synAccent[i].store (o.synAccent[i].load()); }
        tempoX10.store (o.tempoX10.load()); swing.store (o.swing.load()); bars.store (o.bars.load());
        beat.store (o.beat.load()); lastStep.store (o.lastStep.load());
        for (int i = 0; i < NumFx; ++i) { fxType[i].store (o.fxType[i].load()); fxA[i].store (o.fxA[i].load()); fxB[i].store (o.fxB[i].load()); }
        fxChain.store (o.fxChain.load());
    }

    bool isEmpty() const
    {
        for (auto& p : parts) if (! p.isEmpty()) return false;
        for (auto& l : lanes) if (l.part.load() >= 0) return false;
        for (auto& a : accent) if (a.load() != 0) return false;
        for (auto& a : synAccent) if (a.load() != 0) return false;
        if (tempoX10.load() != 1200 || swing.load() != 50 || bars.load() != 1 || beat.load() != 0 || lastStep.load() != 16 || fxChain.load() != 0)
            return false;
        for (int i = 0; i < NumFx; ++i)
            if (fxType[i].load() != defaultFxType[i] || fxA[i].load() != defaultFxA[i] || fxB[i].load() != defaultFxB[i]) return false;
        return true;
    }

    /** Finds the lane for (part,param) or claims a free one. Returns -1 if all 24 lanes are in use. */
    int findOrCreateLane (int part, int param, bool trigHoldMode, float fillValue)
    {
        for (int i = 0; i < NumLanes; ++i)
            if (lanes[i].part.load() == part && lanes[i].param.load() == param) return i;
        for (int i = 0; i < NumLanes; ++i)
            if (lanes[i].part.load() < 0)
            {
                for (auto& x : lanes[i].v) x.store (fillValue);
                lanes[i].param.store (param);
                lanes[i].trigHold.store (trigHoldMode);
                lanes[i].part.store (part);
                return i;
            }
        return -1;
    }
};
}
