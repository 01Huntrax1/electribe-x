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
};

namespace SampleBank
{
    const juce::StringArray& names();
    int count();
    std::unique_ptr<Sample> generate (int index);

    /** Default sample per part (index into names()). */
    inline constexpr int defaultSample[16] = { 1, 0, 3, 6, 8, 9, 11, 13, 14, 7, 16, 17, 20, 21, 23, 29 };
}
}
