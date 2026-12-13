#pragma once
#include <cmath>
#include <algorithm>
#include "SampleBank.h"
#include "Parameters.h"

namespace esx
{
struct FilterCoeffs
{
    float a1 = 0, a2 = 0, a3 = 0, k = 1;
    int type = 0;   // 0 off, 1 LPF, 2 HPF, 3 BPF
};

/** One sample-playback voice with amp envelope, gate and a TPT state-variable filter. */
struct Voice
{
    const Sample* s = nullptr;
    double pos = 0.0, regionStart = 0.0, regionEnd = 0.0;
    bool active = false, reversed = false, loop = false;
    bool attacking = false, releasing = false, infinite = true, fading = false;
    float vel = 1.0f, env = 0.0f, attackInc = 1.0f, decayCoef = 1.0f, relCoef = 0.99f;
    float fade = 1.0f, fadeDec = 0.0f;
    int gateRemaining = -1;
    float ic1 = 0.0f, ic2 = 0.0f;

    void start (const Sample* smp, float velocity, bool rev, float startNorm, bool lp,
                float attackMs, float decayMs, int gateSamples, double sr)
    {
        s = smp;
        const int n = (int) s->data.size();
        regionStart = std::floor ((double) startNorm * (double) (n - 4));
        regionEnd = (double) (n - 1);
        reversed = rev;
        loop = lp;
        vel = velocity;
        pos = rev ? regionEnd - 1.0 : regionStart;
        active = true;
        releasing = false;
        fading = false;
        fade = 1.0f;
        ic1 = ic2 = 0.0f;

        if (attackMs > 0.5f) { env = 0.0f; attacking = true; attackInc = (float) (1000.0 / ((double) attackMs * sr)); }
        else                 { env = 1.0f; attacking = false; attackInc = 1.0f; }

        infinite = decayMs >= decayInfinite;
        decayCoef = infinite ? 1.0f : (float) std::exp (std::log (0.001) / ((double) decayMs * 0.001 * sr));
        relCoef = (float) std::exp (std::log (0.001) / (0.004 * sr));
        gateRemaining = gateSamples > 0 ? gateSamples : -1;
    }

    void release()          { if (active) releasing = true; }
    void startFade (double sr) { fading = true; fade = 1.0f; fadeDec = (float) (1.0 / (0.003 * sr)); }

    float process (double ratio, const FilterCoeffs& f)
    {
        if (! active) return 0.0f;

        const auto& d = s->data;
        const int n = (int) d.size();
        int i0 = (int) pos;
        if (i0 < 0) i0 = 0;
        if (i0 > n - 2) i0 = n - 2;
        const float fr = (float) (pos - (double) i0);
        float y = d[(size_t) i0] + (d[(size_t) i0 + 1] - d[(size_t) i0]) * fr;

        // advance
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

        // envelope
        if (attacking)        { env += attackInc; if (env >= 1.0f) { env = 1.0f; attacking = false; } }
        else if (releasing)   env *= relCoef;
        else if (! infinite)  env *= decayCoef;
        if (! attacking && env < 0.0003f) active = false;

        if (gateRemaining >= 0 && --gateRemaining < 0) { releasing = true; gateRemaining = -1; }

        y *= env * vel;

        if (f.type > 0)
        {
            const float v3 = y - ic2;
            const float v1 = f.a1 * ic1 + f.a2 * v3;
            const float v2 = ic2 + f.a2 * ic1 + f.a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            y = f.type == 1 ? v2 : (f.type == 2 ? y - f.k * v1 - v2 : v1 * f.k);
        }

        if (fading)
        {
            y *= fade;
            fade -= fadeDec;
            if (fade <= 0.0f) { active = false; fading = false; }
        }
        return y;
    }
};

/** A Part = one sample slot with a current and a fading-out voice. */
struct Part
{
    Voice cur, old;
    float sm[NumMotion] = {};         // smoothed effective values
    float lfoPhase = 0.0f;
    float audGain = 1.0f;             // mute/solo smoothing
    float held = 0.0f;
    int holdCounter = 0;
    int rollRemaining = 0, rollTimer = 0, rollInterval = 0, rollGate = -1;
    float rollVel = 1.0f;
};
}
