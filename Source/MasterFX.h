#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <cmath>

namespace esx
{
/** Master section: tempo-synced ping-pong delay, reverb, 3-band EQ, compressor, drive, master level. */
class MasterFX
{
public:
    struct Params
    {
        float delayBeats = 0.75f, delayFb = 0.4f, delayRet = 0.5f;
        float rvbSize = 0.5f, rvbDamp = 0.5f, rvbRet = 0.5f;
        float eqLow = 0, eqMid = 0, eqHigh = 0;
        float comp = 0.3f, drive = 0.0f, master = 0.8f;
        double bpm = 120.0;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const size_t maxDelay = (size_t) (sr * 4.0) + 8;
        for (auto& b : dbuf) b.assign (maxDelay, 0.0f);
        wpos = 0;
        curDelay = (float) (sr * 0.375);
        fbLp[0] = fbLp[1] = 0.0f;
        reverb.setSampleRate (sr);
        reverb.reset();
        for (auto& band : eq) for (auto& f : band) f.reset();
        lastEq[0] = lastEq[1] = lastEq[2] = 1000.0f;
        env = 0.0f;
        compGain = 1.0f;
    }

    void process (juce::AudioBuffer<float>& main, juce::AudioBuffer<float>& delayIn,
                  juce::AudioBuffer<float>& rvbIn, int n, const Params& p)
    {
        float* L = main.getWritePointer (0);
        float* R = main.getNumChannels() > 1 ? main.getWritePointer (1) : main.getWritePointer (0);
        const float* dInL = delayIn.getReadPointer (0);
        const float* dInR = delayIn.getReadPointer (1);

        // ---- delay (ping-pong)
        const size_t len = dbuf[0].size();
        const float targetDelay = std::min ((float) (p.delayBeats * 60.0 / p.bpm * sr), (float) len - 4.0f);
        for (int i = 0; i < n; ++i)
        {
            curDelay += (targetDelay - curDelay) * 0.0006f;
            float rd = (float) wpos - curDelay;
            while (rd < 0.0f) rd += (float) len;
            const size_t i0 = (size_t) rd % len, i1 = (i0 + 1) % len;
            const float fr = rd - std::floor (rd);
            const float rL = dbuf[0][i0] + (dbuf[0][i1] - dbuf[0][i0]) * fr;
            const float rR = dbuf[1][i0] + (dbuf[1][i1] - dbuf[1][i0]) * fr;

            fbLp[0] += (rL - fbLp[0]) * 0.45f;
            fbLp[1] += (rR - fbLp[1]) * 0.45f;
            const float in = 0.5f * (dInL[i] + dInR[i]);
            dbuf[0][(size_t) wpos] = in + fbLp[1] * p.delayFb;
            dbuf[1][(size_t) wpos] = fbLp[0] * p.delayFb;
            wpos = (wpos + 1) % (int) len;

            L[i] += rL * p.delayRet;
            R[i] += rR * p.delayRet;
        }

        // ---- reverb
        juce::Reverb::Parameters rp;
        rp.roomSize = p.rvbSize;
        rp.damping = p.rvbDamp;
        rp.wetLevel = 0.33f;
        rp.dryLevel = 0.0f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        reverb.processStereo (rvbIn.getWritePointer (0), rvbIn.getWritePointer (1), n);
        main.addFrom (0, 0, rvbIn, 0, 0, n, p.rvbRet);
        if (main.getNumChannels() > 1) main.addFrom (1, 0, rvbIn, 1, 0, n, p.rvbRet);

        // ---- EQ
        const float eqv[3] = { p.eqLow, p.eqMid, p.eqHigh };
        if (eqv[0] != lastEq[0] || eqv[1] != lastEq[1] || eqv[2] != lastEq[2])
        {
            for (int c = 0; c < 2; ++c)
            {
                eq[0][c].setCoefficients (juce::IIRCoefficients::makeLowShelf (sr, 120.0, 0.7, juce::Decibels::decibelsToGain (eqv[0])));
                eq[1][c].setCoefficients (juce::IIRCoefficients::makePeakFilter (sr, 1000.0, 0.8, juce::Decibels::decibelsToGain (eqv[1])));
                eq[2][c].setCoefficients (juce::IIRCoefficients::makeHighShelf (sr, 6000.0, 0.7, juce::Decibels::decibelsToGain (eqv[2])));
            }
            lastEq[0] = eqv[0]; lastEq[1] = eqv[1]; lastEq[2] = eqv[2];
        }
        if (eqv[0] != 0.0f || eqv[1] != 0.0f || eqv[2] != 0.0f)
            for (int b = 0; b < 3; ++b)
            {
                eq[b][0].processSamples (L, n);
                if (main.getNumChannels() > 1) eq[b][1].processSamples (R, n);
            }

        // ---- compressor, drive, master, soft clip
        const float atk = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));
        const float rel = 1.0f - std::exp (-1.0f / (0.12f * (float) sr));
        const float thr = -4.0f - 26.0f * p.comp;
        const float makeup = 0.4f * (4.0f + 26.0f * p.comp) * 0.75f;
        const float dk = 1.0f + p.drive * 5.0f;
        const float dnorm = 1.0f / std::tanh (dk);

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (p.comp > 0.001f)
            {
                const float pk = std::max (std::abs (l), std::abs (r));
                env += (pk - env) * (pk > env ? atk : rel);
                const float db = 20.0f * std::log10 (env + 1.0e-9f);
                const float over = db - thr;
                const float gr = over > 0.0f ? over * 0.75f : 0.0f;
                const float g = std::pow (10.0f, (makeup - gr) / 20.0f);
                compGain += (g - compGain) * 0.01f;
                l *= compGain; r *= compGain;
            }
            if (p.drive > 0.001f) { l = std::tanh (l * dk) * dnorm; r = std::tanh (r * dk) * dnorm; }
            l *= p.master; r *= p.master;
            L[i] = softClip (l);
            R[i] = softClip (r);
        }
    }

private:
    static float softClip (float x)
    {
        const float a = std::abs (x);
        if (a < 0.9f) return x;
        const float y = 0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f);
        return x < 0.0f ? -y : y;
    }

    double sr = 44100.0;
    std::vector<float> dbuf[2];
    int wpos = 0;
    float curDelay = 0.0f, fbLp[2] = { 0.0f, 0.0f };
    juce::Reverb reverb;
    juce::IIRFilter eq[3][2];
    float lastEq[3] = { 1000.0f, 1000.0f, 1000.0f };
    float env = 0.0f, compGain = 1.0f;
};
}
