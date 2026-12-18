#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace esx
{
/** Mono sample held in memory. Built-in samples are synthesised at start-up. */
struct Sample
{
    std::vector<float> data;
    double sampleRate = 44100.0;
    juce::String name;
    float tuneCents = 0.0f;   // applied by keyboard parts so the loop sits exactly on C3
};

namespace SampleBank
{
    const juce::StringArray& names();
    int count();
    std::unique_ptr<Sample> generate (int index);

    /** Default sample per part (index into names()). */
    inline constexpr int defaultSample[22] = { 1, 0, 3, 6, 7, 8, 9, 11, 13, 32, 33, 34, 35, 37, 0, 0, 32, 32, 32, 32, 32, 0 };
}
}
