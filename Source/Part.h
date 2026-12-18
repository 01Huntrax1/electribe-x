#pragma once
#include <cmath>
#include <algorithm>
#include "SampleBank.h"
#include "Parameters.h"
#include "Synth.h"

namespace esx
{
struct FilterCoeffs
{
    float a1 = 0, a2 = 0, a3 = 0, k = 1;
    int type = 0;        // 0 LPF, 1 HPF, 2 BPF, 3 BPF+
    bool bypass = true;
};

inline float runFilter (const FilterCoeffs& f, float x, float& ic1, float& ic2)
{
    const float v3 = x - ic2;
    const float v1 = f.a1 * ic1 + f.a2 * v3;
    const float v2 = ic2 + f.a2 * ic1 + f.a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    switch (f.type)
    {
        case 0:  return v2;
        case 1:  return x - f.k * v1 - v2;
        case 2:  return v1 * f.k;
        default: return x + v1 * f.k * 1.5f;   // BPF+ : band-pass added to the original
    }
}

/** Sample playback voice: one-shot / looped / reversed / time-stretched, with amp EG, filter EG and gate. */
struct Voice
{
    struct StartArgs
    {
        const Sample* s = nullptr;
        float vel = 1.0f;
        bool reverse = false, loop = false, decayEg = true, stretch = false;
        double regionStart = 0.0, regionEnd = 0.0;
        double stretchInc = 1.0;       // source samples per output sample (stretch mode)
        float egSeconds = 0.5f;
        int gateSamples = -1;
        double sr = 44100.0;
        int synType = -1;              // >= 0: synth oscillator instead of sample playback
    };

    static constexpr int grainLen = 2048;

    const Sample* s = nullptr;
    double pos = 0.0, regionStart = 0.0, regionEnd = 0.0, tinc = 1.0;
    double gs[2] = { 0.0, 0.0 };
    int ga[2] = { 0, 0 };
    bool active = false, reversed = false, loop = false, stretch = false;
    bool releasing = false, infinite = true, fading = false;
    float vel = 1.0f, env = 0.0f, attackInc = 0.02f, decayCoef = 1.0f, relCoef = 0.99f, fenv = 1.0f, fenvCoef = 0.999f;
    float fade = 1.0f, fadeDec = 0.0f;
    int gateRemaining = -1;
    float ic1 = 0.0f, ic2 = 0.0f;
    bool attacking = false;
    int synType = -1;
    float edit1 = 0.0f, edit2 = 64.0f, drive = 0.0f;
    double sampleRate = 44100.0;
    SynthOsc osc;

    void start (const StartArgs& a)
    {
        s = a.s;
        synType = a.synType;
        sampleRate = a.sr;
        if (synType >= 0) osc.reset();
        regionStart = a.regionStart;
        regionEnd = a.regionEnd;
        reversed = a.reverse;
        loop = a.loop;
        stretch = a.stretch;
        tinc = a.stretchInc;
        vel = a.vel;
        pos = reversed ? regionEnd - 1.0 : regionStart;
        gs[0] = gs[1] = regionStart;
        ga[0] = 0; ga[1] = -grainLen / 2;
        active = true;
        releasing = false;
        fading = false;
        fade = 1.0f;
        ic1 = ic2 = 0.0f;
        env = 0.0f; attacking = true;
        attackInc = (float) (1.0 / (0.002 * a.sr));
        infinite = ! a.decayEg;
        decayCoef = (float) std::exp (std::log (0.001) / ((double) a.egSeconds * a.sr));
        fenv = 1.0f;
        fenvCoef = decayCoef;
        relCoef = (float) std::exp (std::log (0.001) / (0.004 * a.sr));
        gateRemaining = a.gateSamples > 0 ? a.gateSamples : -1;
    }

    void release()             { if (active) releasing = true; }
    void startFade (double sr) { fading = true; fade = 1.0f; fadeDec = (float) (1.0 / (0.003 * sr)); }

    float read (double p) const
    {
        const auto& d = s->data;
        const int n = (int) d.size();
        int i0 = (int) p;
        if (i0 < 0) i0 = 0;
        if (i0 > n - 2) i0 = n - 2;
        const float fr = (float) (p - (double) i0);
        return d[(size_t) i0] + (d[(size_t) i0 + 1] - d[(size_t) i0]) * fr;
    }

    double wrap (double p) const
    {
        const double span = std::max (1.0, regionEnd - regionStart);
        while (p >= regionEnd) p -= span;
        while (p < regionStart) p += span;
        return p;
    }

    /** Raw (unfiltered) output for one sample. */
    float generate (double ratio)
    {
        float y = 0.0f;
        if (synType >= 0 && synType < 13) return osc.tick (synType, ratio, edit1, edit2, sampleRate);
        if (stretch)
        {
            for (int g = 0; g < 2; ++g)
            {
                if (ga[g] < 0) { ++ga[g]; continue; }
                const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) ga[g] / (float) grainLen);
                y += w * read (wrap (gs[g] + (double) ga[g] * ratio));
                if (++ga[g] >= grainLen) { ga[g] = 0; gs[g] = pos; }
            }
            pos = wrap (pos + tinc);
            return y;
        }

        y = read (pos);
        const double span = std::max (1.0, regionEnd - regionStart);
        if (! reversed)
        {
            pos += ratio;
            if (pos >= regionEnd) { if (loop) pos = regionStart + std::fmod (pos - regionStart, span); else active = false; }
        }
        else
        {
            pos -= ratio;
            if (pos <= regionStart) { if (loop) pos = regionEnd - std::fmod (regionStart - pos, span); else active = false; }
        }
        return y;
    }

    float process (double ratio, const FilterCoeffs& f)
    {
        if (! active) return 0.0f;
        float y = generate (ratio);
        if (synType == 13)
            y = osc.combProcess (y, edit1 / 127.0f * 0.96f, SynthOsc::combFreq (edit2), sampleRate) * 0.7f;

        if (attacking)       { env += attackInc; if (env >= 1.0f) { env = 1.0f; attacking = false; } }
        else if (releasing)  env *= relCoef;
        else if (! infinite) env *= decayCoef;
        fenv *= fenvCoef;
        if (! attacking && env < 0.0003f) active = false;
        if (gateRemaining >= 0 && --gateRemaining < 0) { releasing = true; gateRemaining = -1; }

        y *= env * vel;
        if (drive > 0.001f) y = std::tanh (y * (1.0f + drive * 6.0f)) / (1.0f + drive * 1.5f);
        if (! f.bypass) y = runFilter (f, y, ic1, ic2);

        if (fading)
        {
            y *= fade;
            fade -= fadeDec;
            if (fade <= 0.0f) { active = false; fading = false; }
        }
        return y;
    }
};

/** Event waiting for its swing / trigger-position delay. */
struct PendingTrigger
{
    bool valid = false;
    int delay = 0;
    float vel = 1.0f;
    int gate = -1;
    int note = 60;
    bool roll = false, tie = false;
    int step = 0;
};

struct Part
{
    Voice cur, old;
    float sm[NumMParams] = {};          // smoothed effective values (hardware scale)
    float held[NumMParams] = {};        // trig-hold latches
    float modPhase = 0.0f, shValue = 0.0f;
    float audGain = 1.0f;
    float noteSemis = 0.0f, targetNote = 0.0f;   // keyboard glide
    int note = 60;
    PendingTrigger pending;
    int rollRemaining = 0, rollTimer = 0, rollInterval = 0, rollGate = -1;
    float rollVel = 1.0f;
    float inIc1 = 0.0f, inIc2 = 0.0f;   // audio-in filter state
    unsigned holdValid = 0;             // bit per MParam: trig-hold latch holds a value
};
}
