#include "SampleBank.h"
#include <cmath>
#include <functional>

namespace esx
{
namespace
{
constexpr double SR = 44100.0;
constexpr double PI = 3.14159265358979323846;
using Buf = std::vector<float>;

Buf mk (double seconds) { return Buf ((size_t) (seconds * SR), 0.0f); }
double noise (juce::Random& r) { return (double) r.nextFloat() * 2.0 - 1.0; }
double sq (double phase) { return std::sin (phase) >= 0.0 ? 1.0 : -1.0; }

/** Cytomic TPT state-variable filter. type: 0 = LP, 1 = BP, 2 = HP */
struct Svf
{
    double ic1 = 0.0, ic2 = 0.0;
    double run (double x, double fc, double q, int type)
    {
        const double g = std::tan (PI * std::min (fc, SR * 0.45) / SR);
        const double k = 1.0 / q;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return type == 0 ? v2 : (type == 1 ? v1 * k : x - k * v1 - v2);
    }
};

Buf kick (double f0, double f1, double sweep, double decay, double len, double drive, double click, juce::Random& r)
{
    Buf b = mk (len);
    double ph = 0.0;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = (double) i / SR;
        const double f = f1 + (f0 - f1) * std::exp (-t / sweep);
        ph += 2.0 * PI * f / SR;
        double s = std::sin (ph) * std::exp (-t / decay);
        s += noise (r) * click * std::exp (-t / 0.002);
        s = std::tanh (s * (1.0 + drive)) / std::tanh (1.0 + drive);
        b[i] = (float) s;
    }
    return b;
}

Buf tom (double f0, double f1, double decay, double len, juce::Random& r)
{
    Buf b = mk (len);
    double ph = 0.0;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = (double) i / SR;
        const double f = f1 + (f0 - f1) * std::exp (-t / 0.03);
        ph += 2.0 * PI * f / SR;
        b[i] = (float) (std::sin (ph) * std::exp (-t / decay) + noise (r) * 0.15 * std::exp (-t / 0.004));
    }
    return b;
}

Buf snare (double toneF, double toneDecay, double noiseDecay, double hp, double toneMix, double len, juce::Random& r)
{
    Buf b = mk (len);
    Svf f;
    double ph = 0.0;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = (double) i / SR;
        ph += 2.0 * PI * (toneF + toneF * 0.6 * std::exp (-t / 0.015)) / SR;
        const double tone = std::sin (ph) * std::exp (-t / toneDecay);
        const double n = f.run (noise (r), hp, 0.7, 2) * std::exp (-t / noiseDecay);
        b[i] = (float) (tone * toneMix + n);
    }
    return b;
}

Buf hat (double decay, double len, double hpf, juce::Random& r)
{
    static const double freqs[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
    Buf b = mk (len);
    Svf f;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const double t = (double) i / SR;
        double m = 0.0;
        for (double fr : freqs) m += sq (2.0 * PI * fr * 2.0 * t);
        m = (m / 6.0) * 0.6 + noise (r) * 0.4;
        b[i] = (float) (f.run (m, hpf, 0.8, 2) * std::exp (-t / decay));
    }
    return b;
}

void normalise (Buf& b, bool fadeTail, float peakTarget = 0.9f)
{
    float peak = 0.0f;
    for (float v : b) peak = std::max (peak, std::abs (v));
    if (peak > 1.0e-6f)
        for (auto& v : b) v *= peakTarget / peak;
    const size_t fade = fadeTail ? std::min<size_t> (64, b.size()) : 0;
    for (size_t i = 0; i < fade; ++i)
        b[b.size() - 1 - i] *= (float) i / (float) fade;
}

double saw (double phase01) { return 2.0 * (phase01 - std::floor (phase01 + 0.5)); }


void place (Buf& dst, const Buf& src, size_t at, float gain = 1.0f)
{
    for (size_t i = 0; i < src.size() && at + i < dst.size(); ++i) dst[at + i] += src[i] * gain;
}

double midiHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }

/** Single-cycle based loop: exactly 26 cycles in 4410 samples (260 Hz, tuned up 11 cents by the keyboard part). */
Buf cycleLoop (const std::function<double (double)>& wave)
{
    Buf b = mk (0.1);
    for (size_t i = 0; i < b.size(); ++i)
        b[i] = (float) wave (26.0 * (double) i / (double) b.size());
    return b;
}

struct Entry { const char* name; std::function<Buf (juce::Random&)> gen; };

const std::vector<Entry>& table()
{
    static const std::vector<Entry> t = {
        { "Kick 808",   [] (juce::Random& r) { return kick (160, 42, 0.04, 0.35, 1.0, 0.3, 0.1, r); } },
        { "Kick Punch", [] (juce::Random& r) { return kick (240, 55, 0.025, 0.14, 0.45, 1.2, 0.3, r); } },
        { "Kick Hard",  [] (juce::Random& r) { return kick (320, 60, 0.015, 0.10, 0.35, 3.0, 0.6, r); } },
        { "Snare 1",    [] (juce::Random& r) { return snare (190, 0.08, 0.14, 1800, 0.7, 0.4, r); } },
        { "Snare 808",  [] (juce::Random& r) { return snare (175, 0.12, 0.22, 1200, 1.0, 0.5, r); } },
        { "Snare Snap", [] (juce::Random& r) { return snare (260, 0.03, 0.07, 3000, 0.4, 0.2, r); } },
        { "Clap", [] (juce::Random& r) {
            Buf b = mk (0.45); Svf bp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                double e = 0.0;
                for (int k = 0; k < 3; ++k)
                    if (t >= k * 0.011 && t < (k + 1) * 0.011) e = std::exp (-(t - k * 0.011) / 0.002);
                if (t >= 0.033) e = std::exp (-(t - 0.033) / 0.06);
                b[i] = (float) (bp.run (noise (r), 1250.0, 1.6, 1) * 3.0 * e);
            }
            return b; } },
        { "Rimshot", [] (juce::Random& r) {
            Buf b = mk (0.12);
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                b[i] = (float) ((std::sin (2 * PI * 500 * t) + 0.7 * std::sin (2 * PI * 1700 * t)) * std::exp (-t / 0.012)
                                + noise (r) * 0.5 * std::exp (-t / 0.003));
            }
            return b; } },
        { "Hat Closed", [] (juce::Random& r) { return hat (0.03, 0.2, 7000, r); } },
        { "Hat Open",   [] (juce::Random& r) { return hat (0.22, 0.9, 6500, r); } },
        { "Hat Pedal",  [] (juce::Random& r) { return hat (0.06, 0.3, 6000, r); } },
        { "Tom Low",    [] (juce::Random& r) { return tom (150, 90, 0.28, 0.8, r); } },
        { "Tom Mid",    [] (juce::Random& r) { return tom (220, 140, 0.22, 0.7, r); } },
        { "Tom High",   [] (juce::Random& r) { return tom (320, 210, 0.18, 0.6, r); } },
        { "Cowbell", [] (juce::Random&) {
            Buf b = mk (0.5); Svf bp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double s = sq (2 * PI * 540 * t) + sq (2 * PI * 800 * t);
                b[i] = (float) (bp.run (s, 700.0, 2.5, 1) * (0.7 * std::exp (-t / 0.06) + 0.3 * std::exp (-t / 0.25)));
            }
            return b; } },
        { "Clave", [] (juce::Random&) {
            Buf b = mk (0.15);
            for (size_t i = 0; i < b.size(); ++i)
            { const double t = (double) i / SR; b[i] = (float) (std::sin (2 * PI * 2500 * t) * std::exp (-t / 0.015)); }
            return b; } },
        { "Conga", [] (juce::Random& r) {
            Buf b = mk (0.5); double ph = 0;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                ph += 2 * PI * (300 + 60 * std::exp (-t / 0.02)) / SR;
                b[i] = (float) (std::sin (ph) * std::exp (-t / 0.14) + noise (r) * 0.3 * std::exp (-t / 0.003));
            }
            return b; } },
        { "Shaker", [] (juce::Random& r) {
            Buf b = mk (0.2); Svf bp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double env = std::min (t / 0.02, 1.0) * std::exp (-t / 0.05);
                b[i] = (float) (bp.run (noise (r), 7500.0, 1.2, 1) * env);
            }
            return b; } },
        { "Crash", [] (juce::Random& r) { return hat (0.7, 2.2, 3500, r); } },
        { "Ride", [] (juce::Random&) {
            static const double ratios[6] = { 1.0, 1.51, 2.12, 2.77, 3.46, 4.31 };
            Buf b = mk (1.6);
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR; double s = 0.0;
                for (int k = 0; k < 6; ++k) s += std::sin (2 * PI * 780 * ratios[k] * t + k) * std::exp (-t / (0.5 - 0.05 * k));
                b[i] = (float) s;
            }
            return b; } },
        { "Sub Bass", [] (juce::Random&) {
            Buf b = mk (1.2);
            for (size_t i = 0; i < b.size(); ++i)
            { const double t = (double) i / SR; b[i] = (float) (std::tanh (1.6 * std::sin (2 * PI * 55 * t)) * std::exp (-t / 0.7)); }
            return b; } },
        { "Saw Bass", [] (juce::Random&) {
            Buf b = mk (0.9); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double cutoff = 160.0 + 1800.0 * std::exp (-t / 0.12);
                b[i] = (float) (lp.run (saw (55.0 * t) + 0.5 * saw (55.3 * t), cutoff, 1.8, 0) * std::exp (-t / 0.5));
            }
            return b; } },
        { "Square Lead", [] (juce::Random&) {
            Buf b = mk (0.8); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double pw = 0.5 + 0.35 * std::sin (2 * PI * 4 * t);
                const double ph = std::fmod (220.0 * t, 1.0);
                const double s = ph < pw ? 1.0 : -1.0;
                b[i] = (float) (lp.run (s, 3200.0, 0.9, 0) * std::exp (-t / 0.45));
            }
            return b; } },
        { "Synth Stab", [] (juce::Random&) {
            static const double notes[3] = { 130.81, 155.56, 196.0 };
            Buf b = mk (0.8); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR; double s = 0.0;
                for (double n : notes) s += saw (n * t) + saw (n * 1.007 * t);
                const double cutoff = 500.0 + 4500.0 * std::exp (-t / 0.1);
                b[i] = (float) (lp.run (s, cutoff, 1.2, 0) * std::exp (-t / 0.3));
            }
            return b; } },
        { "Pad", [] (juce::Random&) {
            Buf b = mk (2.4); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double env = std::min (t / 0.35, 1.0) * std::exp (-std::max (0.0, t - 0.6) / 0.9);
                const double s = saw (164.81 * t) + saw (164.81 * 1.006 * t) + saw (164.81 * 0.994 * t) + saw (246.94 * t) * 0.5;
                b[i] = (float) (lp.run (s, 1400.0, 0.8, 0) * env);
            }
            return b; } },
        { "FM Bell", [] (juce::Random&) {
            Buf b = mk (1.8);
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double mod = std::sin (2 * PI * 880 * 1.41 * t) * 3.0 * std::exp (-t / 0.4);
                b[i] = (float) (std::sin (2 * PI * 440 * t + mod) * std::exp (-t / 0.6));
            }
            return b; } },
        { "Zap", [] (juce::Random&) {
            Buf b = mk (0.35); double ph = 0;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                ph += 2 * PI * (80 + 3500 * std::exp (-t / 0.05)) / SR;
                b[i] = (float) (std::sin (ph) * std::exp (-t / 0.12));
            }
            return b; } },
        { "Noise Burst", [] (juce::Random& r) {
            Buf b = mk (0.5);
            for (size_t i = 0; i < b.size(); ++i) b[i] = (float) (noise (r) * std::exp (-((double) i / SR) / 0.12));
            return b; } },
        { "Riser", [] (juce::Random& r) {
            Buf b = mk (1.6); Svf f;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                b[i] = (float) (f.run (noise (r), 200.0 + 8000.0 * (t / 1.6) * (t / 1.6), 2.0, 0) * (t / 1.6));
            }
            return b; } },
        { "Pluck", [] (juce::Random& r) {
            // Karplus-Strong
            const int period = (int) (SR / 220.0);
            Buf b = mk (1.0);
            std::vector<float> line ((size_t) period);
            for (auto& v : line) v = (float) noise (r);
            size_t idx = 0;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const float cur = line[idx], nxt = line[(idx + 1) % line.size()];
                line[idx] = 0.4985f * (cur + nxt);
                b[i] = cur;
                idx = (idx + 1) % line.size();
            }
            return b; } },
        { "Vox Hit", [] (juce::Random&) {
            Buf b = mk (0.5); Svf f1, f2;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const double src = saw (140.0 * t);
                b[i] = (float) ((f1.run (src, 700.0, 6.0, 1) + 0.6 * f2.run (src, 1200.0, 7.0, 1))
                                * std::min (t / 0.01, 1.0) * std::exp (-t / 0.18));
            }
            return b; } },
        { "Stick", [] (juce::Random& r) {
            Buf b = mk (0.05);
            for (size_t i = 0; i < b.size(); ++i) b[i] = (float) (noise (r) * std::exp (-((double) i / SR) / 0.004));
            return b; } },
        { "Break 120", [] (juce::Random& r) {
            Buf b = mk (2.0);
            const size_t stepLen = (size_t) (SR * 0.125);
            auto k = kick (240, 55, 0.025, 0.14, 0.45, 1.2, 0.3, r);
            auto s = snare (190, 0.08, 0.14, 1800, 0.7, 0.4, r);
            auto h = hat (0.03, 0.2, 7000, r);
            auto ho = hat (0.15, 0.5, 6500, r);
            for (int st : { 0, 6, 10 }) place (b, k, (size_t) st * stepLen, 1.0f);
            for (int st : { 4, 12 }) place (b, s, (size_t) st * stepLen, 0.9f);
            place (b, s, 15 * stepLen, 0.3f);
            place (b, s, 7 * stepLen, 0.25f);
            for (int st = 0; st < 16; st += 2) place (b, st == 14 ? ho : h, (size_t) st * stepLen, st % 4 == 0 ? 0.6f : 0.4f);
            return b; } },
        { "Chord Loop 120", [] (juce::Random&) {
            static const double chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
            Buf b = mk (2.0); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const int ci = std::min (3, (int) (t / 0.5));
                const double lt = t - ci * 0.5;
                const double env = std::min (lt / 0.01, 1.0) * (lt < 0.4 ? 1.0 : std::exp (-(lt - 0.4) / 0.03));
                double s = 0.0;
                for (double n : chords[ci]) s += saw (midiHz (n) * t) + saw (midiHz (n) * 1.005 * t);
                b[i] = (float) (lp.run (s, 1800.0, 0.9, 0) * env);
            }
            return b; } },
        { "Bass Loop 120", [] (juce::Random&) {
            static const double notes[8] = { 33, 33, 36, 33, 29, 29, 31, 28 };
            Buf b = mk (2.0); Svf lp;
            for (size_t i = 0; i < b.size(); ++i)
            {
                const double t = (double) i / SR;
                const int ni = std::min (7, (int) (t / 0.25));
                const double lt = t - ni * 0.25;
                const double env = std::min (lt / 0.005, 1.0) * std::exp (-lt / 0.18);
                const double f = midiHz (notes[ni]);
                const double s = saw (f * t) * 0.6 + std::sin (2 * PI * f * t) * 0.8;
                b[i] = (float) (lp.run (s, 500.0 + 900.0 * std::exp (-lt / 0.08), 1.4, 0) * env);
            }
            return b; } },
        { "Loop Saw", [] (juce::Random&) {
            return cycleLoop ([] (double ph) { double s = 0; for (int h = 1; h <= 24; ++h) s += std::sin (2 * PI * h * ph) / h; return s * 0.6; }); } },
        { "Loop Square", [] (juce::Random&) {
            return cycleLoop ([] (double ph) { double s = 0; for (int h = 1; h <= 25; h += 2) s += std::sin (2 * PI * h * ph) / h; return s * 0.8; }); } },
        { "Loop Organ", [] (juce::Random&) {
            return cycleLoop ([] (double ph) {
                return 0.5 * std::sin (2 * PI * ph) + 0.4 * std::sin (4 * PI * ph) + 0.3 * std::sin (6 * PI * ph)
                     + 0.2 * std::sin (8 * PI * ph) + 0.15 * std::sin (12 * PI * ph) + 0.1 * std::sin (16 * PI * ph); }); } },
    };
    return t;
}
}

namespace SampleBank
{
const juce::StringArray& names()
{
    static const juce::StringArray n = [] {
        juce::StringArray a;
        for (auto& e : table()) a.add (e.name);
        return a;
    }();
    return n;
}

int count() { return (int) table().size(); }

std::unique_ptr<Sample> generate (int index)
{
    index = juce::jlimit (0, count() - 1, index);
    juce::Random rng (1234 + index);
    auto s = std::make_unique<Sample>();
    s->data = table()[(size_t) index].gen (rng);
    const bool isLoop = juce::String (table()[(size_t) index].name).contains ("Loop") || juce::String (table()[(size_t) index].name).startsWith ("Break");
    normalise (s->data, ! isLoop);
    s->sampleRate = SR;
    s->name = table()[(size_t) index].name;
    if (s->name.startsWith ("Loop ")) s->tuneCents = 11.03f;
    return s;
}
}
}
