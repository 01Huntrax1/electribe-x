// Offline smoke test: renders the demo pattern, exercises MIDI, motion, song mode, state round-trip.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include "../Source/PluginEditor.h"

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

static void snapshot (ESXProcessor& p, const juce::File& out, int page)
{
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (page > 0) // switch page by clicking the page buttons via the component tree
        for (auto* c : ed->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c))
                if (b->getButtonText() == (page == 1 ? "FX" : "SONG") && b->getBounds().getY() == 108) b->triggerClick();
    p.internalPlay.store (true);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m;
    for (int i = 0; i < 40; ++i) p.processBlock (buf, m);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    out.deleteFile();
    juce::FileOutputStream os (out);
    png.writeImageToStream (img, os);
    p.internalPlay.store (false);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
    {
        ESXProcessor sp; sp.setPlayConfigDetails (0, 2, 44100.0, 512); sp.prepareToPlay (44100.0, 512);
        snapshot (sp, juce::File (argv[2]), argc > 3 ? juce::String (argv[3]).getIntValue() : 0);
        return 0;
    }
    const double sr = 44100.0;
    ESXProcessor p;
    p.setPlayConfigDetails (0, 2, sr, 512);
    p.prepareToPlay (sr, 512);

    // 1. silence when stopped
    auto idle = render (p, 4410, 512);
    CHECK (idle.getMagnitude (0, 4410) < 1.0e-6f, "silent while stopped");

    // 2. demo pattern plays: 2 bars at 120 BPM (4 s)
    p.internalPlay.store (true);
    auto out = render (p, (int) (sr * 4.0), 480);
    float peak = out.getMagnitude (0, out.getNumSamples());
    std::printf("      peak=%.3f rms=%.4f\n", peak, rms (out, 0, out.getNumSamples()));
    CHECK (peak > 0.2f && peak <= 1.0f, "pattern produces audio within [-1,1]");
    CHECK (std::isfinite (rms (out, 0, out.getNumSamples())), "no NaN/inf");
    // kick on step 0 -> energy right at the start; step 1 region (offbeat 16th) lower than step 0
    CHECK (rms (out, 0, 2000) > 0.02f, "step 0 triggers at sample 0");
    // pattern repeats every 2 seconds: compare first 100 ms of bar 1 and bar 2
    float a = rms (out, 0, 4410), b = rms (out, (int) (sr * 2.0), 4410);
    CHECK (std::abs (a - b) < 0.35f * a, "bar 2 repeats bar 1");

    // 3. write a WAV for listening
    {
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile ("esx_demo.wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 16, {}, 0));
        if (w) w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::printf("      wrote %s\n", f.getFullPathName().toRawUTF8());
    }

    // 4. stop -> decays to silence
    p.internalPlay.store (false);
    render (p, (int) (sr * 6.0), 512);
    auto tail = render (p, 4410, 512);
    CHECK (tail.getMagnitude (0, 4410) < 1.0e-3f, "stops and decays to silence");

    // 5. MIDI note triggers a part
    juce::MidiBuffer mb; mb.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 120), 10);
    auto hit = render (p, 4410, 512, &mb);
    CHECK (rms (hit, 0, 4410) > 0.01f, "MIDI note 36 triggers part 1");

    // 6. motion recording writes into the pattern
    p.apvts.getParameter (esx::pid (0, "cutoff"))->setValueNotifyingHost (0.3f);
    p.currentPattern.store (1);
    p.motionRec.store (true);
    p.internalPlay.store (true);
    render (p, 2000, 512);
    p.apvts.getParameter (esx::pid (0, "cutoff"))->setValueNotifyingHost (0.6f);
    render (p, 512, 512);
    CHECK ((p.bank[1].parts[0].motionOn.load() & (1u << esx::MCutoff)) != 0, "motion recording sets motionOn");
    p.motionRec.store (false);
    p.internalPlay.store (false);
    render (p, 512, 512);

    // 7. song mode switches patterns
    p.songClear();
    p.currentPattern.store (0); p.songInsert (0);
    p.currentPattern.store (1); p.songInsert (1);
    p.songMode.store (true);
    p.internalPlay.store (true);
    render (p, (int) (sr * 2.5), 512);   // past the end of pattern A
    CHECK (p.currentPattern.load() == 1, "song mode advanced to pattern B");
    p.internalPlay.store (false);
    render (p, 512, 512);

    // 8. state round trip
    p.songMode.store (false);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    ESXProcessor q;
    q.setPlayConfigDetails (0, 2, sr, 512);
    q.prepareToPlay (sr, 512);
    q.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (int s = 0; s < esx::NumSteps; ++s)
        same = same && q.bank[0].parts[0].steps[s].load() == p.bank[0].parts[0].steps[s].load();
    CHECK (same, "pattern data survives state round trip");
    CHECK (q.songLen.load() == 2, "song survives state round trip");
    CHECK ((q.bank[1].parts[0].motionOn.load() & (1u << esx::MCutoff)) != 0, "motion data survives state round trip");

    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
