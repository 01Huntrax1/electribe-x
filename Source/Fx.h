#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <cmath>
#include "Parameters.h"

namespace esx
{
namespace dsp
{
struct DelayLine
{
    std::vector<float> buf;
    int w = 0;
    void init (int n) { buf.assign ((size_t) n + 4, 0.0f); w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    int size() const { return (int) buf.size(); }
    void write (float x) { buf[(size_t) w] = x; if (++w >= size()) w = 0; }
    float read (float d) const
    {
        float r = (float) w - d;
        const float n = (float) size();
        while (r < 0.0f) r += n;
        while (r >= n) r -= n;
        const int i0 = (int) r;
        const int i1 = i0 + 1 >= size() ? 0 : i0 + 1;
        const float f = r - (float) i0;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * f;
    }
};

/** TPT state-variable filter. */
struct Svf
{
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    // out: lp, bp, hp
    void run (float x, float g, float k, float& lp, float& bp, float& hp)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct Allpass1
{
    float z = 0;
    float run (float x, float a) { const float y = a * x + z; z = x - a * y; return y; }
};
}

/** One of the three ESX-1 effect processors. Any of the 16 effect types can be selected. */
class FxUnit
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int maxD = (int) (sr * 4.5);
        for (auto& d : dl) d.init (maxD);
        for (auto& d : pitchDl) d.init ((int) (sr * 0.2));
        for (auto& d : grainDl) d.init ((int) (sr * 1.2));
        reverb.setSampleRate (sr);
        resetState();
        lastType = -1;
    }

    void process (int type, int a, int b, float* L, float* R, int n, double bpm)
    {
        if (type != lastType) { resetState(); lastType = type; }
        const float fa = (float) a / 127.0f, fb = (float) b / 127.0f;
        const float fsr = (float) sr;

        switch (type)
        {
        case 0:   // CHO/FLG
        {
            const float rate = 0.1f + fa * 6.0f;
            const float inc = rate / fsr;
            for (int i = 0; i < n; ++i)
            {
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
                const float mL = std::sin (6.2831853f * lfo), mR = std::sin (6.2831853f * (lfo + 0.25f));
                const float baseD = 0.007f * fsr, modD = 0.005f * fsr * fb;
                const float wL = dl[0].read (baseD + modD * mL), wR = dl[1].read (baseD + modD * mR);
                dl[0].write (L[i] + wL * 0.25f * fb);
                dl[1].write (R[i] + wR * 0.25f * fb);
                L[i] = L[i] * 0.7f + wL * 0.7f;
                R[i] = R[i] * 0.7f + wR * 0.7f;
            }
            break;
        }
        case 1:   // PHASER
        {
            const float rate = 0.05f + fa * 5.0f;
            const float inc = rate / fsr;
            for (int i = 0; i < n; ++i)
            {
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
                const float f = 300.0f * std::pow (10.0f, 1.0f * (0.5f + 0.5f * std::sin (6.2831853f * lfo)));
                const float t = std::tan (3.14159265f * juce::jmin (f, fsr * 0.45f) / fsr);
                const float c = (t - 1.0f) / (t + 1.0f);
                const float feedback = 0.7f * fb;
                float x[2] = { L[i], R[i] };
                for (int ch = 0; ch < 2; ++ch)
                {
                    float y = x[ch] + phFb[ch] * feedback;
                    for (int s = 0; s < 4; ++s) y = ap[ch][s].run (y, c);
                    phFb[ch] = y;
                    x[ch] = (x[ch] + y) * 0.5f;
                }
                L[i] = x[0]; R[i] = x[1];
            }
            break;
        }
        case 2:   // RING MOD
        {
            const float f = 20.0f * std::pow (250.0f, fa);
            const float inc = f / fsr;
            for (int i = 0; i < n; ++i)
            {
                lfo += inc; if (lfo >= 1.0f) lfo -= 1.0f;
                const float m = std::sin (6.2831853f * lfo);
                L[i] = L[i] * (1.0f - fb) + L[i] * m * fb;
                R[i] = R[i] * (1.0f - fb) + R[i] * m * fb;
            }
            break;
        }
        case 3:   // COMPRESSOR
        {
            const float thr = -6.0f - fa * 30.0f;
            const float atk = 1.0f - std::exp (-1.0f / ((0.001f + 0.05f * fb) * fsr));
            const float rel = 1.0f - std::exp (-1.0f / (0.12f * fsr));
            const float makeup = juce::Decibels::decibelsToGain ((-thr) * 0.5f);
            for (int i = 0; i < n; ++i)
            {
                const float pk = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                env += (pk - env) * (pk > env ? atk : rel);
                const float db = 20.0f * std::log10 (env + 1.0e-9f);
                const float over = db - thr;
                const float g = over > 0.0f ? juce::Decibels::decibelsToGain (-over * 0.75f) : 1.0f;
                cgain += (g - cgain) * 0.02f;
                L[i] *= cgain * makeup; R[i] *= cgain * makeup;
            }
            break;
        }
        case 4:   // DECIMATOR
        {
            const int hold = 1 + (int) ((1.0f - fa) * (1.0f - fa) * 40.0f);
            const float bits = 16.0f - (1.0f - fb) * 13.0f;
            const float lv = std::exp2 (bits - 1.0f);
            for (int i = 0; i < n; ++i)
            {
                if (--decCount <= 0)
                {
                    decCount = hold;
                    decHeld[0] = std::round (L[i] * lv) / lv;
                    decHeld[1] = std::round (R[i] * lv) / lv;
                }
                L[i] = decHeld[0]; R[i] = decHeld[1];
            }
            break;
        }
        case 5:   // EQ (a = low, b = high)
        {
            const float lowDb = ((float) a - 64.0f) / 63.0f * 12.0f, highDb = ((float) b - 64.0f) / 63.0f * 12.0f;
            if (lowDb != lastEq[0] || highDb != lastEq[1])
            {
                for (int c = 0; c < 2; ++c)
                {
                    eq[0][c].setCoefficients (juce::IIRCoefficients::makeLowShelf (sr, 100.0, 0.7, juce::Decibels::decibelsToGain (lowDb)));
                    eq[1][c].setCoefficients (juce::IIRCoefficients::makeHighShelf (sr, 8000.0, 0.7, juce::Decibels::decibelsToGain (highDb)));
                }
                lastEq[0] = lowDb; lastEq[1] = highDb;
            }
            for (int s = 0; s < 2; ++s) { eq[s][0].processSamples (L, n); eq[s][1].processSamples (R, n); }
            break;
        }
        case 6: case 7:   // LPF / HPF
        {
            const float f = juce::jlimit (20.0f, fsr * 0.45f, cutoffHz ((float) a));
            const float g = std::tan (3.14159265f * f / fsr);
            const float k = 1.0f / (0.5f + fb * 12.0f);
            for (int i = 0; i < n; ++i)
            {
                float lp, bp, hp;
                svf[0].run (L[i], g, k, lp, bp, hp); L[i] = type == 6 ? lp : hp;
                svf[1].run (R[i], g, k, lp, bp, hp); R[i] = type == 6 ? lp : hp;
            }
            break;
        }
        case 8:   // REVERB
        {
            juce::Reverb::Parameters rp;
            rp.roomSize = 0.3f + 0.69f * fa;
            rp.damping = 0.45f;
            rp.wetLevel = fb * 0.4f;
            rp.dryLevel = 1.0f - 0.5f * fb;
            rp.width = 1.0f;
            reverb.setParameters (rp);
            reverb.processStereo (L, R, n);
            break;
        }
        case 9:   // MOD DELAY
        {
            const float d = juce::jlimit (8.0f, (float) dl[0].size() - 8.0f, (float) (syncDelayBeatsFor ((float) a) * 60.0 / bpm * sr));
            for (int i = 0; i < n; ++i)
            {
                lfo += 0.7f / fsr; if (lfo >= 1.0f) lfo -= 1.0f;
                const float m = std::sin (6.2831853f * lfo) * fb * 0.004f * fsr;
                const float wL = dl[0].read (d + m), wR = dl[1].read (d - m);
                dl[0].write (L[i] + wL * 0.45f);
                dl[1].write (R[i] + wR * 0.45f);
                L[i] += wL * 0.6f; R[i] += wR * 0.6f;
            }
            break;
        }
        case 10:  // GRAIN SHIFTER (grain repeater)
        {
            const int grain = juce::jmax (64, (int) ((0.2f - 0.19f * fa) * fsr));
            for (int i = 0; i < n; ++i)
            {
                grainDl[0].write (L[i]);
                grainDl[1].write (R[i]);
                if (--grainCount <= 0)
                {
                    grainCount = grain / 2;
                    grainPhase[nextGrain] = 0;
                    grainLen[nextGrain] = grain;
                    grainStart[nextGrain] = grain + (int) (rng.nextFloat() * 0.25f * fsr * fa);
                    nextGrain ^= 1;
                }
                float wl = 0.0f, wr = 0.0f;
                for (int gI = 0; gI < 2; ++gI)
                {
                    if (grainPhase[gI] >= grainLen[gI]) continue;
                    const float ph = (float) grainPhase[gI] / (float) grainLen[gI];
                    const float win = 0.5f - 0.5f * std::cos (6.2831853f * ph);
                    const float back = (float) grainStart[gI] - (float) grainPhase[gI];
                    wl += grainDl[0].read (back) * win;
                    wr += grainDl[1].read (back) * win;
                    ++grainPhase[gI];
                }
                L[i] = L[i] * (1.0f - fb) + wl * fb;
                R[i] = R[i] * (1.0f - fb) + wr * fb;
            }
            break;
        }
        case 11:  // TALKING MOD
        {
            static const float vow[5][2] = { { 800, 1200 }, { 400, 2000 }, { 300, 2500 }, { 500, 900 }, { 300, 700 } };
            const float pos = fa * 4.0f;
            const int i0 = juce::jmin (3, (int) pos);
            const float fr = pos - (float) i0;
            const float f1 = vow[i0][0] + (vow[i0 + 1][0] - vow[i0][0]) * fr;
            float f2 = vow[i0][1] + (vow[i0 + 1][1] - vow[i0][1]) * fr + ((float) b - 64.0f) / 63.0f * 600.0f;
            f2 = juce::jlimit (400.0f, 5000.0f, f2);
            const float g1 = std::tan (3.14159265f * f1 / fsr), g2 = std::tan (3.14159265f * f2 / fsr);
            const float k = 1.0f / 6.0f;
            for (int i = 0; i < n; ++i)
            {
                float lp, bp1, bp2, hp, x[2] = { L[i], R[i] };
                for (int ch = 0; ch < 2; ++ch)
                {
                    svf[ch].run (x[ch], g1, k, lp, bp1, hp);
                    svf2[ch].run (x[ch], g2, k, lp, bp2, hp);
                    x[ch] = (bp1 + bp2) * 0.9f * (k * 2.0f) * 3.0f + x[ch] * 0.1f;
                }
                L[i] = x[0]; R[i] = x[1];
            }
            break;
        }
        case 12:  // PITCH SHIFTER
        {
            const float cents = ((float) a - 64.0f) / 63.0f * 2400.0f;
            const float ratio = std::exp2 (cents / 1200.0f);
            const float win = 0.05f * fsr;
            const float inc = (1.0f - ratio) / win;
            for (int i = 0; i < n; ++i)
            {
                pitchDl[0].write (L[i]);
                pitchDl[1].write (R[i]);
                pitchPhase += inc;
                while (pitchPhase >= 1.0f) pitchPhase -= 1.0f;
                while (pitchPhase < 0.0f) pitchPhase += 1.0f;
                const float p1 = pitchPhase, p2 = std::fmod (pitchPhase + 0.5f, 1.0f);
                const float g1 = std::sin (3.14159265f * p1), g2 = std::sin (3.14159265f * p2);
                const float d1 = p1 * win + 2.0f, d2 = p2 * win + 2.0f;
                const float wl = pitchDl[0].read (d1) * g1 + pitchDl[0].read (d2) * g2;
                const float wr = pitchDl[1].read (d1) * g1 + pitchDl[1].read (d2) * g2;
                L[i] = L[i] * (1.0f - fb) + wl * fb;
                R[i] = R[i] * (1.0f - fb) + wr * fb;
            }
            break;
        }
        case 13:  // DISTORTION
        {
            const float gain = 1.0f + fa * 40.0f;
            const float level = 0.15f + fb * 1.0f;
            const float norm = 1.0f / std::tanh (juce::jmin (gain, 3.0f));
            for (int i = 0; i < n; ++i)
            {
                L[i] = std::tanh (L[i] * gain) * norm * level * 0.5f;
                R[i] = std::tanh (R[i] * gain) * norm * level * 0.5f;
            }
            break;
        }
        case 14: case 15:  // BPM SYNC DELAY / SHORT DELAY (stereo cross)
        {
            const float d = type == 14
                ? (float) (syncDelayBeatsFor ((float) a) * 60.0 / bpm * sr)
                : (0.001f + fa * 0.25f) * fsr;
            const float dc = juce::jlimit (8.0f, (float) dl[0].size() - 8.0f, d);
            const float fbk = fb * 0.88f;
            for (int i = 0; i < n; ++i)
            {
                dSmooth += (dc - dSmooth) * 0.001f;
                const float wL = dl[0].read (dSmooth), wR = dl[1].read (dSmooth);
                dl[0].write (L[i] + wR * fbk);
                dl[1].write (R[i] + wL * fbk);
                L[i] += wL * 0.7f; R[i] += wR * 0.7f;
            }
            break;
        }
        default: break;
        }
    }

private:
    void resetState()
    {
        for (auto& d : dl) d.clear();
        for (auto& d : pitchDl) d.clear();
        for (auto& d : grainDl) d.clear();
        reverb.reset();
        for (auto& s : svf) s.reset();
        for (auto& s : svf2) s.reset();
        for (auto& c : ap) for (auto& s : c) s.z = 0;
        phFb[0] = phFb[1] = 0; lfo = 0; env = 0; cgain = 1; decCount = 0; decHeld[0] = decHeld[1] = 0;
        for (auto& band : eq) for (auto& f : band) f.reset();
        lastEq[0] = lastEq[1] = 1000.0f;
        pitchPhase = 0; grainCount = 0; grainPhase[0] = grainPhase[1] = 100000; grainLen[0] = grainLen[1] = 1;
        grainStart[0] = grainStart[1] = 0; nextGrain = 0; dSmooth = (float) (sr * 0.25);
    }

    double sr = 44100.0;
    int lastType = -1;
    dsp::DelayLine dl[2], pitchDl[2], grainDl[2];
    dsp::Svf svf[2], svf2[2];
    dsp::Allpass1 ap[2][4];
    juce::Reverb reverb;
    juce::IIRFilter eq[2][2];
    juce::Random rng;
    float phFb[2] = {}, lfo = 0, env = 0, cgain = 1, lastEq[2] = { 1000.0f, 1000.0f };
    float decHeld[2] = {}, pitchPhase = 0, dSmooth = 0;
    int decCount = 0, grainCount = 0, nextGrain = 0;
    int grainPhase[2] = { 100000, 100000 }, grainLen[2] = { 1, 1 }, grainStart[2] = { 0, 0 };
};
}
