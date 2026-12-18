#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace esx
{
/**
 * Oscillators for the EMX-1 style synth parts. Approximations of the 14 hardware oscillator types:
 *  0 Wave Form  1 Dual OSC  2 Chord  3 Unison  4 Ring Mod  5 OSC Sync  6 Cross Mod
 *  7 VPM  8 Wave Shape  9 Additive  10 Comb  11 Formant  12 Noise  13 PCM+Comb (sample + comb, see Voice)
 * Edit 1 / Edit 2 use the hardware 0..127 scale (Edit 2 is bipolar around 64 for the pitch-type edits).
 */
struct SynthOsc
{
    static constexpr int combLen = 2048;
    static constexpr float twoPi = 6.28318530718f;

    double ph[5] = { 0, 0, 0, 0, 0 };
    float comb[combLen] = {};
    int ci = 0;
    float lp = 0.0f, hold = 0.0f, y1 = 0.0f, y2 = 0.0f;
    double holdPh = 0.0;
    uint32_t rng = 22222u;

    void reset()
    {
        for (auto& p : ph) p = 0.0;
        std::fill (std::begin (comb), std::end (comb), 0.0f);
        ci = 0; lp = hold = y1 = y2 = 0.0f; holdPh = 0.0;
    }

    float noise() { rng = rng * 1664525u + 1013904223u; return (float) (int32_t) rng * (1.0f / 2147483648.0f); }

    static float blep (double t, double dt)
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    static float saw (double p, double dt)    { return (float) (2.0 * p - 1.0) - blep (p, dt); }
    static float square (double p, double dt)
    {
        float y = p < 0.5 ? 1.0f : -1.0f;
        y += blep (p, dt);
        y -= blep (std::fmod (p + 0.5, 1.0), dt);
        return y;
    }
    static float tri (double p) { return (float) (p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p); }
    static float sine (double p) { return std::sin (twoPi * (float) p); }

    /** shape 0..1 morphs sine -> triangle -> saw -> square. */
    static float morph (double p, double dt, float shape)
    {
        const float x = std::min (0.9999f, std::max (0.0f, shape)) * 3.0f;
        const int a = (int) x;
        const float fr = x - (float) a;
        auto w = [&] (int i) { return i == 0 ? sine (p) : i == 1 ? tri (p) : i == 2 ? saw (p, dt) : square (p, dt); };
        return w (a) * (1.0f - fr) + w (a + 1) * fr;
    }

    static double adv (double& p, double inc) { p += inc; if (p >= 1.0) p -= std::floor (p); return p; }
    static double ratio (float semis) { return std::exp2 ((double) semis / 12.0); }
    static double harmonic (float n01) { return 0.25 * std::pow (128.0, (double) n01); }   // 0.25 .. 32

    float combProcess (float x, float fb, float freqHz, double sr)
    {
        const float d = std::min ((float) (combLen - 4), std::max (2.0f, (float) (sr / std::max (20.0f, freqHz))));
        float rp = (float) ci - d;
        while (rp < 0.0f) rp += (float) combLen;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const float delayed = comb[i0 % combLen] * (1.0f - fr) + comb[(i0 + 1) % combLen] * fr;
        const float out = x + fb * delayed;
        comb[ci] = std::tanh (out);
        ci = (ci + 1) % combLen;
        return out * (1.0f - 0.4f * fb);
    }

    static float combFreq (float e2) { return 55.0f * std::pow (2.0f, e2 / 127.0f * 6.0f); }

    /** f = cycles per sample. */
    float tick (int type, double f, float e1raw, float e2raw, double sr)
    {
        const float e1 = e1raw / 127.0f, e2n = e2raw / 127.0f;
        const float b = std::max (-1.0f, std::min (1.0f, (e2raw - 64.0f) / 63.0f));   // bipolar edit 2
        const float semis2 = b * 24.0f;
        f = std::min (f, 0.45);
        switch (type)
        {
            case 0:   // Wave Form: one morphing wave + second oscillator
            {
                const double f2 = f * ratio (semis2);
                const float y = morph (ph[0], f, e1) + morph (ph[1], f2, e1);
                adv (ph[0], f); adv (ph[1], f2);
                return y * 0.35f;
            }
            case 1:   // Dual OSC: two saws, balance
            {
                const double f2 = f * ratio (semis2);
                const float y = saw (ph[0], f) * (1.0f - e1) + saw (ph[1], f2) * e1;
                adv (ph[0], f); adv (ph[1], f2);
                return y * 0.55f;
            }
            case 2:   // Chord
            {
                static const int sets[12][4] = { { 0, 4, 7, 12 }, { 0, 3, 7, 12 }, { 0, 4, 7, 10 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 11 },
                                                 { 0, 3, 6, 12 }, { 0, 3, 6, 9 }, { 0, 4, 8, 12 }, { 0, 5, 7, 12 }, { 0, 2, 7, 12 }, { 0, 5, 7, 10 } };
                const int t = std::min (11, (int) (e1 * 12.0f));
                const int v = (int) std::lround (b * 3.0f);
                int n[4] = { sets[t][0], sets[t][1], sets[t][2], sets[t][3] };
                for (int k = 0; k < std::abs (v); ++k)
                {
                    if (v > 0) { n[k % 4] += 12; }
                    else       { n[3 - k % 4] -= 12; }
                }
                float y = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    const double fk = f * ratio ((float) n[k]);
                    y += saw (ph[k], fk);
                    adv (ph[k], fk);
                }
                return y * 0.22f;
            }
            case 3:   // Unison: 5 detuned saws
            {
                const float d = e1 * 0.5f;
                const double base = f * ratio (semis2);
                float y = 0.0f;
                for (int k = 0; k < 5; ++k)
                {
                    const double fk = base * ratio ((float) (k - 2) * d);
                    y += saw (ph[k], fk);
                    adv (ph[k], fk);
                }
                return y * 0.2f;
            }
            case 4:   // Ring mod
            {
                const double fm = f * ratio (semis2);
                const float car = saw (ph[0], f), mod = sine (ph[1]);
                adv (ph[0], f); adv (ph[1], fm);
                return (car * (1.0f - e1) + car * mod * e1) * 0.6f;
            }
            case 5:   // Osc sync: slave wave hard-synced to the master
            {
                const double fs = f * (1.0 + (double) e2n * 7.0);
                ph[0] += f;
                if (ph[0] >= 1.0) { ph[0] -= std::floor (ph[0]); ph[1] = ph[0] * fs / f; ph[1] -= std::floor (ph[1]); }
                else adv (ph[1], fs);
                return morph (ph[1], fs, 0.34f + e1 * 0.66f) * 0.5f;
            }
            case 6:   // Cross mod
            {
                const double f2 = f * ratio (semis2);
                const float d = e1 * 1.5f;
                const float a = std::sin (twoPi * (float) ph[0] + d * y2);
                const float c = std::sin (twoPi * (float) ph[1] + d * y1);
                y1 = a; y2 = c;
                adv (ph[0], f); adv (ph[1], f2);
                return (a + 0.6f * c) * 0.45f;
            }
            case 7:   // VPM (phase modulation)
            {
                const double fm = f * harmonic (e2n);
                const float y = std::sin (twoPi * (float) ph[0] + e1 * 6.0f * sine (ph[1]));
                adv (ph[0], f); adv (ph[1], std::min (0.45, fm));
                return y * 0.6f;
            }
            case 8:   // Wave shaping (folding)
            {
                const double f2 = f * ratio (semis2);
                const float x = 0.5f * (sine (ph[0]) + sine (ph[1]));
                adv (ph[0], f); adv (ph[1], f2);
                return std::sin (x * (1.0f + e1 * 7.0f) * 1.5707963f) * 0.6f;
            }
            case 9:   // Additive: fundamental + two free harmonics
            {
                const double f2 = std::min (0.45, f * harmonic (e1)), f3 = std::min (0.45, f * harmonic (e2n));
                const float y = sine (ph[0]) * 0.5f + sine (ph[1]) * 0.35f + sine (ph[2]) * 0.35f;
                adv (ph[0], f); adv (ph[1], f2); adv (ph[2], f3);
                return y * 0.7f;
            }
            case 10:  // Comb: saw excitation through a feedback comb
            {
                const float x = saw (ph[0], f) * 0.5f;
                adv (ph[0], f);
                return combProcess (x, e1 * 0.96f, combFreq (e2raw), sr) * 0.7f;
            }
            case 11:  // Formant (FOF-style grains)
            {
                const double p = ph[0];
                const float sh = std::exp2 (b * 0.7f);
                const float decay = 6.0f + (1.0f - e1) * 40.0f;
                const double k1 = 700.0 * sh / (f * sr), k2 = 1250.0 * sh / (f * sr);
                const float env = std::exp (-(float) p * decay);
                const float y = (std::sin (twoPi * (float) (p * k1)) + 0.6f * std::sin (twoPi * (float) (p * k2))) * env;
                adv (ph[0], f);
                return y * 0.7f;
            }
            case 12:  // Noise: sample & hold white noise with tilt filter
            {
                const double rate = std::min (0.5, 100.0 * std::pow (2.0, e1 * 8.0) / sr);
                holdPh += rate;
                if (holdPh >= 1.0) { holdPh -= std::floor (holdPh); hold = noise(); }
                const float c = 0.5f * (1.0f - std::abs (b)) + 0.03f;
                lp += c * (hold - lp);
                return (b < 0.0f ? lp : (hold - lp)) * 0.5f;
            }
            default: return 0.0f;
        }
    }
};
}
