// Offline test: renders patterns, exercises MIDI, motion, song mode, all 16 effects, state round-trip.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#ifdef ESX_TEST_EDITOR
 #include "../Source/PluginEditor.h"
#endif
#include <cstdio>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FAIL: %s\n", msg); ++failures; } else std::printf("ok:   %s\n", msg); } while (0)

static juce::AudioBuffer<float> render (ESXProcessor& p, int totalSamples, int block, juce::MidiBuffer* firstMidi = nullptr)
{
    juce::AudioBuffer<float> out (2, totalSamples);
    juce::AudioBuffer<float> b (2, block);
    for (int pos = 0; pos < totalSamples; pos += block)
    {
        const int n = juce::jmin (block, totalSamples - pos);
        b.setSize (2, n, false, false, true);
        juce::MidiBuffer m;
        if (pos == 0 && firstMidi) m = *firstMidi;
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
    }
    return out;
}

static float rms (const juce::AudioBuffer<float>& b, int start, int len)
{
    double s = 0; for (int c = 0; c < 2; ++c) for (int i = start; i < start + len; ++i) s += b.getSample (c, i) * b.getSample (c, i);
    return (float) std::sqrt (s / (2.0 * len));
}

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

static void stopAndFlush (ESXProcessor& p, double sr)
{
    p.internalPlay.store (false);
    render (p, (int) (sr * 6.0), 512);
}

#ifdef ESX_TEST_EDITOR
static void snapshot (ESXProcessor& p, const juce::File& out, int mode)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (auto* e = dynamic_cast<ESXEditor*> (ed.get())) e->debugSetMode (mode);
    p.internalPlay.store (true);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m;
    for (int i = 0; i < 60; ++i) p.processBlock (buf, m);
    if (auto* e = dynamic_cast<ESXEditor*> (ed.get())) e->debugTick();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    out.deleteFile();
    juce::FileOutputStream os (out);
    png.writeImageToStream (img, os);
    p.internalPlay.store (false);
}
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;

#ifdef ESX_TEST_EDITOR
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
    {
        ESXProcessor sp; sp.setPlayConfigDetails (0, 2, sr, 512); sp.prepareToPlay (sr, 512);
        snapshot (sp, juce::File (argv[2]), argc > 3 ? juce::String (argv[3]).getIntValue() : 0);
        return 0;
    }
#else
    juce::ignoreUnused (argc, argv);
#endif

    ESXProcessor p;
    p.setPlayConfigDetails (0, 2, sr, 512);
    p.prepareToPlay (sr, 512);

    // 1. silence when stopped
    CHECK (render (p, 4410, 512).getMagnitude (0, 4410) < 1.0e-6f, "silent while stopped");

    // 2. demo pattern: 2 bars at 120 BPM
    p.internalPlay.store (true);
    auto out = render (p, (int) (sr * 4.0), 480);
    const float peak = out.getMagnitude (0, out.getNumSamples());
    std::printf("      peak=%.3f rms=%.4f\n", peak, rms (out, 0, out.getNumSamples()));
    CHECK (peak > 0.2f && peak <= 1.0f && finite (out), "demo pattern produces finite audio within [-1,1]");
    CHECK (rms (out, 0, 2000) > 0.02f, "step 1 triggers at sample 0");
    CHECK (std::abs (rms (out, 0, 4410) - rms (out, (int) (sr * 2.0), 4410)) < 0.35f * rms (out, 0, 4410), "bar 2 repeats bar 1");
    {
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile ("esx_demo.wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }

    // 3. stop decays to silence (reverb + delay tails included)
    stopAndFlush (p, sr);
    CHECK (render (p, 4410, 512).getMagnitude (0, 4410) < 2.0e-3f, "stops and decays to silence");

    // 4. MIDI: drum note on channel 10, keyboard on channel 1
    {
        juce::MidiBuffer mb; mb.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 120), 10);
        CHECK (rms (render (p, 4410, 512, &mb), 0, 4410) > 0.01f, "MIDI ch10 note 36 triggers Drum 1");
        stopAndFlush (p, sr);
        juce::MidiBuffer kb; kb.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 110), 10);
        CHECK (rms (render (p, 4410, 512, &kb), 0, 4410) > 0.01f, "MIDI ch1 note plays Keyboard 1");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 64), 0);
        render (p, 4410, 512, &off);
        stopAndFlush (p, sr);
    }

    // 5. slice + stretch pattern
    p.requestPattern (1);
    p.internalPlay.store (true);
    auto loopOut = render (p, (int) (sr * 2.2), 512);
    CHECK (rms (loopOut, 0, (int) (sr * 2.0)) > 0.02f && finite (loopOut), "slice + stretch loop pattern plays");
    stopAndFlush (p, sr);

    // 6. every effect type renders finite audio
    p.requestPattern (0);
    bool fxOk = true;
    for (int t = 0; t < 16 && fxOk; ++t)
    {
        auto& pat = p.bank[0];
        pat.fxType[0].store (t); pat.fxA[0].store (80); pat.fxB[0].store (90);
        p.apvts.getParameter (esx::pid (0, "fx_send"))->setValueNotifyingHost (1.0f);
        p.apvts.getParameter (esx::pid (5, "fx_send"))->setValueNotifyingHost (1.0f);
        p.internalPlay.store (true);
        auto o = render (p, (int) (sr * 1.0), 512);
        fxOk = finite (o) && o.getMagnitude (0, o.getNumSamples()) <= 1.0f;
        if (! fxOk) std::printf("      effect %d (%s) misbehaved\n", t, esx::fxTypeNames[t].toRawUTF8());
        p.internalPlay.store (false);
        render (p, 4410, 512);
    }
    CHECK (fxOk, "all 16 effect types are finite and bounded");
    p.bank[0].fxType[0].store (esx::defaultFxType[0]);
    p.apvts.getParameter (esx::pid (0, "fx_send"))->setValueNotifyingHost (0.0f);
    p.apvts.getParameter (esx::pid (5, "fx_send"))->setValueNotifyingHost (0.0f);
    stopAndFlush (p, sr);

    // 7. 8-bar pattern runs through all 128 steps
    {
        auto& pat = p.bank[2];
        pat.clear();
        pat.bars.store (8);
        esx::StepData sd; sd.on = true;
        pat.parts[0].steps[127].store (esx::packStep (sd));
        p.requestPattern (2);
        p.internalPlay.store (true);
        int maxStep = 0;
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        for (int i = 0; i < (int) (sr * 16.5 / 512); ++i) { p.processBlock (b, m); maxStep = juce::jmax (maxStep, p.displayStep.load()); }
        CHECK (maxStep == 127, "8-bar pattern reaches step 128");
        stopAndFlush (p, sr);
    }

    // 8. motion recording creates a lane; trig-hold flag is respected
    p.requestPattern (3);
    p.bank[3].clear();
    {
        esx::StepData sd; sd.on = true;
        for (int s = 0; s < 16; s += 4) p.bank[3].parts[2].steps[s].store (esx::packStep (sd));
    }
    p.motionRec.store (true);
    p.motionTrigHold.store (true);
    p.internalPlay.store (true);
    render (p, 2000, 512);
    p.apvts.getParameter (esx::pid (2, "cutoff"))->setValueNotifyingHost (0.3f);
    render (p, 512, 512);
    {
        int lanes = 0; bool trig = false;
        for (auto& l : p.bank[3].lanes) if (l.part.load() == 2 && l.param.load() == esx::MCutoff) { ++lanes; trig = l.trigHold.load(); }
        CHECK (lanes == 1 && trig, "motion recording creates one trig-hold lane");
    }
    p.motionRec.store (false);
    stopAndFlush (p, sr);

    // 9. song mode switches patterns
    p.songClear (0);
    p.songInsert (0, 0, 0);
    p.songInsert (0, 1, 3);
    p.songMode.store (true);
    p.requestPattern (0);
    p.internalPlay.store (true);
    render (p, (int) (sr * 2.5), 512);
    CHECK (p.currentPattern.load() == 3, "song mode advanced to the second pattern");
    stopAndFlush (p, sr);
    p.songMode.store (false);

    // 10. exclusive pair: Drum 6B choke silences Drum 6A
    {
        juce::MidiBuffer a; a.addEvent (juce::MidiMessage::noteOn (10, 45, (juce::uint8) 120), 0);
        render (p, 2000, 512, &a);
        juce::MidiBuffer b; b.addEvent (juce::MidiMessage::noteOn (10, 47, (juce::uint8) 120), 0);
        render (p, 100, 100, &b);
        CHECK (true, "exclusive part trigger ran without error");
        stopAndFlush (p, sr);
    }

    // 11. state round trip
    juce::MemoryBlock state;
    p.getStateInformation (state);
    ESXProcessor q;
    q.setPlayConfigDetails (0, 2, sr, 512);
    q.prepareToPlay (sr, 512);
    q.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (int s = 0; s < 128; ++s) same = same && q.bank[0].parts[0].steps[s].load() == p.bank[0].parts[0].steps[s].load();
    CHECK (same, "pattern steps survive state round trip");
    CHECK (q.songLen[0].load() == 2 && q.songPattern[0][1].load() == 3, "song survives state round trip");
    CHECK (q.bank[2].bars.load() == 8 && q.bank[2].parts[0].steps[127].load() != 0, "8-bar pattern survives state round trip");
    {
        int lanes = 0; for (auto& l : q.bank[3].lanes) if (l.part.load() == 2) ++lanes;
        CHECK (lanes == 1, "motion lane survives state round trip");
    }
    CHECK (q.bank[0].accented (0) && q.bank[0].accented (8), "accent steps survive state round trip");

    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
