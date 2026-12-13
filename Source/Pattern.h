#pragma once
#include <atomic>
#include <cstdint>
#include "Parameters.h"

namespace esx
{
/** One sequencer step. Packed into a single 32-bit word so the GUI and audio threads can share it lock-free. */
struct StepData
{
    bool on = false;
    bool roll = false;
    int vel = 100;   // 1..127
    int gate = 0;    // 0 = play sample to its end, 1..127 = gate length in 1/16 steps
    int prob = 100;  // 1..100 %
};

inline uint32_t packStep (const StepData& s)
{
    return (s.on ? 1u : 0u) | (s.roll ? 2u : 0u)
         | ((uint32_t) juce::jlimit (1, 127, s.vel) << 8)
         | ((uint32_t) juce::jlimit (0, 127, s.gate) << 16)
         | ((uint32_t) juce::jlimit (1, 100, s.prob) << 24);
}

inline StepData unpackStep (uint32_t v)
{
    StepData s;
    s.on = (v & 1u) != 0;
    s.roll = (v & 2u) != 0;
    s.vel = (int) ((v >> 8) & 127u);   if (s.vel == 0) s.vel = 100;
    s.gate = (int) ((v >> 16) & 127u);
    s.prob = (int) ((v >> 24) & 127u); if (s.prob == 0) s.prob = 100;
    return s;
}

struct PartPattern
{
    std::atomic<uint32_t> steps[NumSteps];
    std::atomic<uint32_t> activeMask;           // "Active Step": cleared bits mute a step
    std::atomic<uint32_t> motionOn;             // bit per Motion parameter
    std::atomic<float> motion[NumMotion][NumSteps];   // normalised 0..1

    PartPattern() { clear(); }

    void clear()
    {
        for (auto& s : steps) s.store (0);
        activeMask.store (0xFFFFu);
        motionOn.store (0);
        for (auto& row : motion) for (auto& v : row) v.store (0.5f);
    }

    void copyFrom (const PartPattern& o)
    {
        for (int i = 0; i < NumSteps; ++i) steps[i].store (o.steps[i].load());
        activeMask.store (o.activeMask.load());
        motionOn.store (o.motionOn.load());
        for (int m = 0; m < NumMotion; ++m)
            for (int i = 0; i < NumSteps; ++i)
                motion[m][i].store (o.motion[m][i].load());
    }

    bool isEmpty() const
    {
        for (auto& s : steps) if (s.load() != 0) return false;
        return activeMask.load() == 0xFFFFu && motionOn.load() == 0;
    }
};

struct Pattern
{
    PartPattern parts[NumParts];
    std::atomic<int> lastStep { 16 };    // 1..16
    std::atomic<int> resolution { 1 };   // index into resolutions

    void clear()
    {
        for (auto& p : parts) p.clear();
        lastStep.store (16);
        resolution.store (1);
    }

    void copyFrom (const Pattern& o)
    {
        for (int i = 0; i < NumParts; ++i) parts[i].copyFrom (o.parts[i]);
        lastStep.store (o.lastStep.load());
        resolution.store (o.resolution.load());
    }

    bool isEmpty() const
    {
        if (lastStep.load() != 16 || resolution.load() != 1) return false;
        for (auto& p : parts) if (! p.isEmpty()) return false;
        return true;
    }
};
}
