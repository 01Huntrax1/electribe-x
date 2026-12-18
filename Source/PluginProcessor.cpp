#include "PluginProcessor.h"
#include "Vault.h"
#ifndef ESX_NO_EDITOR
 #include "PluginEditor.h"
#endif

using namespace esx;

namespace
{
const std::vector<std::vector<int>>& scaleTable()
{
    // same order as arpScales (31 scales of the EMX-1 / ESX-1 arpeggiator)
    static const std::vector<std::vector<int>> t = {
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
        { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 1, 3, 5, 6, 8, 10 },
        { 0, 2, 3, 4, 7, 9 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 3, 5, 6, 8, 9, 11 }, { 0, 1, 3, 4, 6, 7, 9, 10 },
        { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 1, 4, 5, 7, 8, 11 }, { 0, 1, 4, 6, 7, 9, 11 }, { 0, 1, 3, 6, 7, 8, 11 },
        { 0, 1, 4, 5, 7, 8, 10 }, { 0, 2, 3, 6, 7, 8, 11 }, { 0, 2, 4, 5, 6, 8, 10 }, { 0, 2, 5, 7, 10 }, { 0, 2, 3, 5, 7, 9, 11 },
        { 0, 1, 3, 7, 8 }, { 0, 1, 5, 7, 8 }, { 0, 4, 5, 7, 11 }, { 0, 2, 4, 6, 8, 10 },
        { 0, 3, 6, 9 }, { 0, 4, 8 }, { 0, 5, 10 }, { 0, 7 }, { 0 } };
    return t;
}
}

//==============================================================================
ESXProcessor::ESXProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Audio In", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Main", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Indiv 3/4", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "ESX", createLayout()),
      bank (new Pattern[NumPatterns])
{
    for (int i = 0; i < SampleBank::count(); ++i)
        builtin.push_back (SampleBank::generate (i));

    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };

    for (int p = 0; p < NumParts; ++p)
    {
        auto& q = ptrs[p];
        for (int m = 0; m < NumMParams; ++m) q.m[m] = get (pid (p, mKeys[m]));
        q.ampEg = get (pid (p, "amp_eg"));     q.roll = get (pid (p, "roll"));       q.rollType = get (pid (p, "roll_type"));
        q.fxSel = get (pid (p, "fx_sel"));     q.fxSend = get (pid (p, "fx_send"));  q.reverse = get (pid (p, "reverse"));
        q.out = get (pid (p, "out"));          q.accentSw = get (pid (p, "accent_sw")); q.swingSw = get (pid (p, "swing_sw"));
        q.mute = get (pid (p, "mute"));        q.solo = get (pid (p, "solo"));       q.modType = get (pid (p, "mod_type"));
        q.modDest = get (pid (p, "mod_dest")); q.modSync = get (pid (p, "mod_sync")); q.fType = get (pid (p, "f_type"));
        q.stretchStep = get (pid (p, "stretch_step")); q.sliceN = get (pid (p, "slice_n"));
        q.oscType = get (pid (p, "osc_type")); q.tune = get (pid (p, "tune"));

        const int sampleIdx = (int) *get (pid (p, "sample"));
        activeSample[p].store (builtin[(size_t) juce::jlimit (0, (int) builtin.size() - 1, sampleIdx)].get());
        hasUser[(size_t) p].store (false);
        partFlash[p].store (0.0f);
        noteMap[p].store (defaultNote[p]);

        for (int m = 0; m < NumMParams; ++m)
        {
            lastNorm[p][m].store ((mDef[m] - mLo[m]) / (mHi[m] - mLo[m]));
            target[p][m] = parts[p].sm[m] = q.m[m]->load();
            apvts.addParameterListener (pid (p, mKeys[m]), this);
        }
        apvts.addParameterListener (pid (p, "sample"), this);
    }

    for (int i = 0; i < 5; ++i) midiChSynth[i].store (3 + i);
    for (auto& x : patternSet) x.store (-1);
    for (auto& x : chainQueue) x.store (0);
    extClockP = get ("extclock");
    hostSyncP = get ("hostsync"); masterP = get ("master"); tubeP = get ("tube");

    for (int s = 0; s < NumSongs; ++s)
    {
        songLen[s].store (0);
        for (int i = 0; i < SongLen; ++i) { songPattern[s][i].store (0); songRepeat[s][i].store (1); }
    }

    loadDemoPattern();
}

ESXProcessor::~ESXProcessor()
{
    for (int p = 0; p < NumParts; ++p)
    {
        apvts.removeParameterListener (pid (p, "sample"), this);
        for (int m = 0; m < NumMParams; ++m)
            apvts.removeParameterListener (pid (p, mKeys[m]), this);
    }
}

bool ESXProcessor::hasEditor() const
{
#ifdef ESX_NO_EDITOR
    return false;
#else
    return true;
#endif
}

juce::AudioProcessorEditor* ESXProcessor::createEditor()
{
#ifdef ESX_NO_EDITOR
    return nullptr;
#else
    return new ESXEditor (*this);
#endif
}

bool ESXProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! layouts.outputBuses[i].isDisabled() && layouts.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    for (int i = 0; i < layouts.inputBuses.size(); ++i)
        if (! layouts.inputBuses[i].isDisabled() && layouts.inputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void ESXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    smCoef = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));
    const int n = juce::jmax (samplesPerBlock, 64);
    for (auto& b : fxBus) b.setSize (2, n);
    inBuf.setSize (2, n);
    for (auto& f : fx) f.prepare (sr);
    for (auto& p : parts) { p.cur.active = p.old.active = false; p.rollRemaining = 0; p.pending.valid = false; }
    wasRunning = false;
    isPlaying.store (false);
    bpm = bank[(size_t) currentPattern.load()].tempoX10.load() / 10.0;
    updateStepRate();
}

//==============================================================================
void ESXProcessor::updateStepRate()
{
    const auto& pat = bank[(size_t) currentPattern.load()];
    const double spb = beatStepsPerBeat[juce::jlimit (0, 3, pat.beat.load())];
    stepsPerSample = bpm / 60.0 / sr * spb;
    stepLenSamples = sr * 60.0 / bpm / spb;
}

void ESXProcessor::requestPattern (int index)
{
    index = juce::jlimit (0, NumPatterns - 1, index);
    if (isPlaying.load()) requestedPattern.store (index);
    else                  currentPattern.store (index);
}

void ESXProcessor::togglePlay() { internalPlay.store (! internalPlay.load()); }

void ESXProcessor::triggerPad (int part, float velocity, bool on, int note)
{
    const auto scope = padFifo.write (1);
    scope.forEach ([&] (int i) { padEvents[i] = { part, velocity, on, note }; });
}

void ESXProcessor::songInsert (int song, int slot, int pattern)
{
    song = juce::jlimit (0, NumSongs - 1, song);
    const int len = songLen[song].load();
    if (len >= SongLen) return;
    slot = juce::jlimit (0, len, slot);
    for (int i = len; i > slot; --i)
    {
        songPattern[song][i].store (songPattern[song][i - 1].load());
        songRepeat[song][i].store (songRepeat[song][i - 1].load());
    }
    songPattern[song][slot].store (juce::jlimit (0, NumPatterns - 1, pattern));
    songRepeat[song][slot].store (1);
    songLen[song].store (len + 1);
}

void ESXProcessor::songDelete (int song, int slot)
{
    song = juce::jlimit (0, NumSongs - 1, song);
    const int len = songLen[song].load();
    if (slot < 0 || slot >= len) return;
    for (int i = slot; i < len - 1; ++i)
    {
        songPattern[song][i].store (songPattern[song][i + 1].load());
        songRepeat[song][i].store (songRepeat[song][i + 1].load());
    }
    songLen[song].store (len - 1);
}

void ESXProcessor::songClear (int song) { songLen[juce::jlimit (0, NumSongs - 1, song)].store (0); }

void ESXProcessor::recordFxMotion (int fx_, int ab, int value)
{
    const int step = displayStep.load();
    if (! motionRec.load() || ! isPlaying.load() || step < 0) return;
    auto& pat = bank[(size_t) currentPattern.load()];
    const int param = fx_ * 2 + ab;
    const float prev = (float) (ab == 0 ? pat.fxA[fx_].load() : pat.fxB[fx_].load()) / 127.0f;
    const int lane = pat.findOrCreateLane (FxLanePart, param, false, prev);
    if (lane >= 0) pat.lanes[lane].v[step].store ((float) value / 127.0f);
}

//==============================================================================
// Samples
juce::String ESXProcessor::getPartSampleName (int part) const
{
    if (partTypes[part] == AudioIn) return "AUDIO IN";
    if (partTypes[part] == Accent) return part == synthAccentPart ? "SYN ACCENT" : "ACCENT";
    if (partTypes[part] == Synth)
    {
        const int t = juce::jlimit (0, oscTypes.size() - 1, (int) apvts.getRawParameterValue (pid (part, "osc_type"))->load());
        if (t != 13) return oscTypes[t].toUpperCase();
    }
    if (hasUser[(size_t) part].load()) return userName[part];
    const int idx = juce::jlimit (0, (int) builtin.size() - 1, (int) apvts.getRawParameterValue (pid (part, "sample"))->load());
    return builtin[(size_t) idx]->name;
}

float ESXProcessor::getPartSampleSeconds (int part) const
{
    if (auto* s = activeSample[part].load())
        return (float) ((double) s->data.size() / s->sampleRate);
    return 0.0f;
}

void ESXProcessor::selectBuiltinSample (int part, int index)
{
    index = juce::jlimit (0, (int) builtin.size() - 1, index);
    hasUser[(size_t) part].store (false);
    activeSample[part].store (builtin[(size_t) index].get());
}

bool ESXProcessor::loadUserSample (int part, const juce::File& file)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 16) return false;

    const int len = (int) juce::jmin ((juce::int64) (reader->sampleRate * 30.0), reader->lengthInSamples);
    const int chans = (int) juce::jmax (1u, reader->numChannels);
    juce::AudioBuffer<float> tmp (chans, len);
    reader->read (&tmp, 0, len, 0, true, true);

    auto s = std::make_unique<Sample>();
    s->data.assign ((size_t) len, 0.0f);
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < len; ++i)
            s->data[(size_t) i] += tmp.getSample (c, i) / (float) chans;
    s->sampleRate = reader->sampleRate;
    s->name = file.getFileNameWithoutExtension();

    const Sample* raw = s.get();
    {
        const juce::ScopedLock sl (userLock);
        userSamples.push_back (std::move (s));
    }
    // keep a copy in the Sound Vault so the sample survives the original being moved
    const auto vaultFile = Vault::add (file);
    userName[part] = raw->name;
    userPath[part] = (vaultFile.existsAsFile() ? vaultFile : file).getFullPathName();
    hasUser[(size_t) part].store (true);
    activeSample[part].store (raw);
    return true;
}

/** Sample edit: normalise a copy of the active sample so the original (possibly shared) data stays untouched. */
void ESXProcessor::normaliseSample (int part)
{
    const Sample* src = activeSample[part].load();
    if (src == nullptr) return;
    auto s = std::make_unique<Sample> (*src);
    float peak = 0.0f;
    for (float v : s->data) peak = juce::jmax (peak, std::abs (v));
    if (peak < 1.0e-6f) return;
    for (auto& v : s->data) v *= 0.98f / peak;
    const Sample* raw = s.get();
    {
        const juce::ScopedLock sl (userLock);
        userSamples.push_back (std::move (s));
    }
    if (! hasUser[(size_t) part].load())
    {
        userName[part] = src->name + " (norm)";
        userPath[part] = {};
        hasUser[(size_t) part].store (true);
    }
    activeSample[part].store (raw);
}

//==============================================================================
void ESXProcessor::parameterChanged (const juce::String& id, float newValue)
{
    if (! id.startsWithChar ('p')) return;
    const int us = id.indexOfChar ('_');
    if (us < 2) return;
    const int part = id.substring (1, us).getIntValue() - 1;
    if (part < 0 || part >= NumParts) return;
    const auto key = id.substring (us + 1);

    if (key == "sample")
    {
        if (! hasUser[(size_t) part].load())
            activeSample[part].store (builtin[(size_t) juce::jlimit (0, (int) builtin.size() - 1, (int) newValue)].get());
        return;
    }

    for (int m = 0; m < NumMParams; ++m)
    {
        if (key != mKeys[m]) continue;
        const float norm = (newValue - mLo[m]) / (mHi[m] - mLo[m]);
        const int step = displayStep.load();
        if (motionRec.load() && isPlaying.load() && step >= 0)
        {
            auto& pat = bank[(size_t) currentPattern.load()];
            const int lane = pat.findOrCreateLane (part, m, motionTrigHold.load(), lastNorm[part][m].load());
            if (lane >= 0) pat.lanes[lane].v[step].store (norm);
        }
        lastNorm[part][m].store (norm);
        return;
    }
}

//==============================================================================
void ESXProcessor::applyLanes (int step)
{
    for (auto& r : laneKind) for (auto& k : r) k = 0;
    for (auto& r : fxLaneOn) for (auto& k : r) k = false;
    auto& pat = bank[(size_t) currentPattern.load()];
    for (auto& l : pat.lanes)
    {
        const int part = l.part.load(), param = l.param.load();
        if (part < 0) continue;
        const float v = l.v[step].load();
        if (part < NumParts && param >= 0 && param < NumMParams)
        {
            laneKind[part][param] = l.trigHold.load() ? 2 : 1;
            laneVal[part][param] = mLo[param] + (mHi[param] - mLo[param]) * v;
        }
        else if (part == FxLanePart && param >= 0 && param < NumFx * 2)
        {
            fxLaneVal[param / 2][param % 2] = v * 127.0f;
            fxLaneOn[param / 2][param % 2] = true;
        }
    }
}

void ESXProcessor::refreshTargets (int p)
{
    const bool run = isPlaying.load();
    for (int m = 0; m < NumMParams; ++m)
    {
        float v = ptrs[p].m[m]->load();
        if (run)
        {
            if (laneKind[p][m] == 1) v = laneVal[p][m];
            else if (laneKind[p][m] == 2 && (parts[p].holdValid & (1u << m))) v = parts[p].held[m];
        }
        target[p][m] = v;
    }
}

void ESXProcessor::firePart (int p, float vel, int gateSamples, int note, bool tie, int step)
{
    const auto type = partTypes[p];
    if (type == Accent || type == AudioIn || ! audible[p]) return;
    const Sample* s = activeSample[p].load();
    if (s == nullptr || s->data.size() < 8) return;

    auto& q = ptrs[p];
    auto& P = parts[p];
    juce::ignoreUnused (step);
    if (type == Drum || type == Slice) lastDrumPart = p;

    if (const int ex = exclusivePartner[p]; ex >= 0) parts[ex].cur.release();

    for (int m = 0; m < NumMParams; ++m)
        if (laneKind[p][m] == 2)
        {
            P.held[m] = laneVal[p][m];
            P.holdValid |= 1u << m;
            target[p][m] = P.held[m];
        }
    if (! P.cur.active && ! P.old.active)
        for (int m = 0; m < NumMParams; ++m) P.sm[m] = target[p][m];

    const int n = (int) s->data.size();
    const double startFrac = juce::jlimit (0.0f, 0.9f, target[p][MStart] / 127.0f * 0.9f);

    Voice::StartArgs a;
    a.s = s; a.vel = vel; a.sr = sr;
    a.decayEg = (int) q.ampEg->load() == 0;
    a.egSeconds = egTimeSeconds (target[p][MEgTime]);
    a.gateSamples = gateSamples;
    a.regionStart = std::floor (startFrac * (double) (n - 4));
    a.regionEnd = (double) (n - 1);

    switch (type)
    {
        case Drum:
            a.reverse = q.reverse->load() > 0.5f;
            break;
        case Slice:
        {
            const int cnt = sliceCountValues[juce::jlimit (0, 3, (int) q.sliceN->load())];
            const int idx = ((note - 36) % cnt + cnt) % cnt;
            a.regionStart = std::floor ((double) idx * (double) n / cnt);
            a.regionEnd = std::floor ((double) (idx + 1) * (double) n / cnt) - 1.0;
            a.reverse = q.reverse->load() > 0.5f;
            break;
        }
        case Stretch:
        {
            a.stretch = true;
            a.loop = true;
            const double steps = juce::jmax (1.0f, q.stretchStep->load());
            a.stretchInc = (double) n / (steps * stepLenSamples);
            break;
        }
        case Keyboard:
        case Synth:
        {
            a.loop = true;
            if (type == Synth) a.synType = juce::jlimit (0, 13, (int) q.oscType->load());
            P.note = note;                                   // raw note (roll re-fires through here and re-applies transpose)
            const int tnote = juce::jlimit (0, 127, note + transpose.load());
            const float glide = juce::jmax (0.0f, target[p][MPitch]) / 63.0f;
            if (P.cur.active && ! P.cur.releasing && glide > 0.02f && ! P.rollRemaining)
            {
                P.targetNote = (float) (tnote - 60);    // legato: glide to the new note
                P.cur.gateRemaining = gateSamples;
                return;
            }
            P.noteSemis = P.targetNote = (float) (tnote - 60);
            break;
        }
        default: break;
    }

    if (tie && P.cur.active)
    {
        P.cur.gateRemaining = gateSamples;
        P.cur.releasing = false;
        return;
    }

    if (P.cur.active) { P.old = P.cur; P.old.startFade (sr); }
    P.cur.start (a);
}

void ESXProcessor::handlePad (int part, float vel, bool on, int note)
{
    if (part < 0 || part >= NumParts) return;
    if (on)
    {
        if (note < 0) note = isNotePart (part) ? 60 : defaultNote[part];
        firePart (part, juce::jlimit (0.05f, 1.0f, vel), -1, note, false, 0);
        partFlash[part].store (1.0f);
        if (recording.load()) recordStep (part, juce::jlimit (1, 127, (int) (vel * 127.0f)), note);
    }
    else if (parts[part].cur.loop)
        parts[part].cur.release();
}

void ESXProcessor::recordStep (int part, int vel, int note)
{
    if (! isPlaying.load()) return;
    auto& pat = bank[(size_t) currentPattern.load()];
    const int total = pat.totalSteps();
    const double frac = stepPos - lastTrigPos;
    const int idx = frac > 0.5 ? (lastTrigStep + 1) % total : lastTrigStep;
    auto& pp = pat.parts[part];
    auto sd = unpackStep (pp.steps[idx].load());
    sd.on = true;
    sd.vel = vel;
    sd.note = note;
    pp.steps[idx].store (packStep (sd));
}

void ESXProcessor::handleCc (int ch, int cc, int value)
{
    if (! midiCcEnabled.load() || cc < ccForParam (0) || cc >= ccForParam (NumMParams)) return;
    int part = -1;
    if (ch == midiChKb1.load()) part = 12;
    else if (ch == midiChKb2.load()) part = 13;
    else
    {
        for (int k = 0; k < 5 && part < 0; ++k) if (ch == midiChSynth[k].load()) part = firstSynthPart + k;
        if (part < 0 && (midiChDrum.load() == 0 || ch == midiChDrum.load())) part = lastDrumPart;
    }
    if (part < 0) return;
    const int m = cc - ccForParam (0);
    if (auto* prm = apvts.getParameter (pid (part, mKeys[m])))
        prm->setValueNotifyingHost ((float) value / 127.0f);
}

/** System real-time messages: tempo follows an external MIDI clock, FA/FB/FC control the transport. */
void ESXProcessor::handleRealtime (const juce::MidiMessage& m)
{
    if (! (extClockP->load() > 0.5f)) return;
    if (m.isMidiClock())
    {
        if (extSamplesSinceTick > 0.0 && extSamplesSinceTick < sr * 0.25)    // ignore the interval before the first tick
        {
            extTickPeriod = extTickPeriod <= 0.0 ? extSamplesSinceTick : extTickPeriod * 0.9 + extSamplesSinceTick * 0.1;
            extBpmEstimate = juce::jlimit (20.0, 300.0, 60.0 * sr / (extTickPeriod * 24.0));
        }
        extSamplesSinceTick = 0.0;
        ++extTickCount;
    }
    else if (m.isMidiStart() || m.isMidiContinue()) { internalPlay.store (true); extTickCount = 0; }
    else if (m.isMidiStop())                        { internalPlay.store (false); }
}

void ESXProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOnOrOff())
    {
        const int ch = m.getChannel(), note = m.getNoteNumber();
        const bool on = m.isNoteOn();
        int part = -1;
        if (ch == midiChKb1.load()) part = 12;
        else if (ch == midiChKb2.load()) part = 13;
        else
        {
            for (int k = 0; k < 5 && part < 0; ++k)
                if (ch == midiChSynth[k].load()) part = firstSynthPart + k;
            if (part < 0 && (midiChDrum.load() == 0 || ch == midiChDrum.load()))
                for (int p = 0; p < NumParts; ++p)
                    if (! isNotePart (p) && partTypes[p] != Accent && noteMap[p].load() == note) { part = p; break; }
        }
        if (part >= 0) handlePad (part, m.getFloatVelocity(), on, note);
    }
    else if (m.isController())
        handleCc (m.getChannel(), m.getControllerNumber(), m.getControllerValue());
    else if (m.isProgramChange())
        requestPattern (m.getProgramChangeNumber() % NumPatterns);
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (auto& p : parts) { p.cur.release(); p.old.active = false; }
}

//==============================================================================
void ESXProcessor::patternWrap()
{
    const int song = currentSong.load();
    if (songMode.load() && songLen[song].load() > 0)
    {
        const int len = songLen[song].load();
        songPos = songPos % len;
        if (++songRepeatCounter >= juce::jmax (1, songRepeat[song][songPos].load()))
        {
            songRepeatCounter = 0;
            songPos = (songPos + 1) % len;
        }
        currentPattern.store (juce::jlimit (0, NumPatterns - 1, songPattern[song][songPos].load()));
        songPosDisplay.store (songPos);
    }
    else if (chainCount.load() > 0)
    {
        currentPattern.store (juce::jlimit (0, NumPatterns - 1, chainQueue[chainRead].load()));
        if (++chainRead >= chainCount.load()) { chainCount.store (0); chainRead = 0; }
        requestedPattern.store (-1);
    }
    else
    {
        const int r = requestedPattern.exchange (-1);
        if (r >= 0) currentPattern.store (r);
    }
}

void ESXProcessor::chainAppend (int pattern)
{
    const int n = chainCount.load();
    if (n >= 32) return;
    chainQueue[n].store (juce::jlimit (0, NumPatterns - 1, pattern));
    chainCount.store (n + 1);
}

void ESXProcessor::chainClear() { chainCount.store (0); chainRead = 0; }

void ESXProcessor::onStep()
{
    auto* pat = &bank[(size_t) currentPattern.load()];
    int total = pat->totalSteps();
    if (stepInPattern >= total)
    {
        patternWrap();
        pat = &bank[(size_t) currentPattern.load()];
        total = pat->totalSteps();
        stepInPattern = 0;
        stepPos = (double) linCount;
        updateStepRate();
    }
    const int s = stepInPattern;

    applyLanes (s);
    for (int p = 0; p < NumParts; ++p) { partStep[p] = s; refreshTargets (p); }

    const double swingFrac = (double) juce::jlimit (50, 75, pat->swing.load()) / 100.0;
    const bool tri = pat->isTriplet();
    const float accentBoost = 1.0f + target[accentPart][MLevel] / 127.0f * 0.6f;
    const float synAccentBoost = 1.0f + target[synthAccentPart][MLevel] / 127.0f * 0.6f;

    for (int p = 0; p < NumParts; ++p)
    {
        if (partTypes[p] == Accent || partTypes[p] == AudioIn) continue;
        const auto sd = unpackStep (pat->parts[p].steps[s].load());
        if (! sd.on) continue;

        auto& q = ptrs[p];
        auto& P = parts[p];
        float vel = (float) sd.vel / 127.0f;
        if (q.accentSw->load() > 0.5f)
        {
            if (partTypes[p] == Synth) { if (pat->synthAccented (s)) vel *= synAccentBoost; }
            else if (pat->accented (s)) vel *= accentBoost;
        }

        int gate = -1;
        if (sd.gate > 0) gate = juce::jmax (8, (int) ((double) sd.gate * 0.25 * stepLenSamples));
        else if (isNotePart (p)) gate = juce::jmax (8, (int) (stepLenSamples * 0.95));

        int delay = 0;
        if (q.swingSw->load() > 0.5f && ! tri && (s & 1))
            delay += (int) ((2.0 * swingFrac - 1.0) * stepLenSamples);
        delay += (int) ((double) sd.trig / 24.0 * stepLenSamples);

        const bool doRoll = sd.roll || q.roll->load() > 0.5f;
        P.pending = { true, delay, vel, gate, sd.note, doRoll, sd.tie, s };
        partFlash[p].store (1.0f);
    }

    lastTrigStep = s;
    lastTrigPos = nextEventPos;
    displayStep.store (s);
    ++stepInPattern;
    ++linCount;
    nextEventPos = (double) linCount;
}

void ESXProcessor::resyncClock (double hostStepPos)
{
    linCount = (int64_t) std::ceil (hostStepPos - 1.0e-6);
    stepPos = hostStepPos;
    nextEventPos = (double) linCount;
    const int total = bank[(size_t) currentPattern.load()].totalSteps();
    stepInPattern = (int) (linCount % total);
}

void ESXProcessor::startClock (bool followHost, double hostStepPos)
{
    songPos = 0;
    songRepeatCounter = 0;
    const int song = currentSong.load();
    if (songMode.load() && songLen[song].load() > 0)
    {
        currentPattern.store (juce::jlimit (0, NumPatterns - 1, songPattern[song][0].load()));
        songPosDisplay.store (0);
    }
    else
    {
        const int r = requestedPattern.exchange (-1);
        if (r >= 0) currentPattern.store (r);
    }

    updateStepRate();
    if (followHost) resyncClock (hostStepPos);
    else
    {
        stepPos = 0.0;
        linCount = 0;
        stepInPattern = 0;
        nextEventPos = 0.0;
    }
    for (auto& P : parts) P.holdValid = 0;
    isPlaying.store (true);
}

void ESXProcessor::arpTick (double stepLen16)
{
    if (! arpHeld.load()) { arpIndex = 0; arpTimer = 0.0; return; }
    if (--arpTimer > 0.0) return;
    arpTimer += stepLen16;

    const auto& scales = scaleTable();
    const auto& sc = scales[(size_t) juce::jlimit (0, (int) scales.size() - 1, arpScale.load())];
    const int octs = juce::jlimit (1, 3, arpRange.load());
    const int count = (int) sc.size() * octs;
    const int idx = arpIndex++ % count;
    const int note = arpRoot.load() + sc[(size_t) (idx % (int) sc.size())] + 12 * (idx / (int) sc.size());
    int part = arpPart.load();
    if (part < 0 || part >= NumParts || ! isNotePart (part)) part = 12;
    firePart (part, 0.8f, juce::jmax (16, (int) (stepLen16 * arpGate.load())), juce::jlimit (0, 127, note), false, 0);
    partFlash[part].store (1.0f);
}

//==============================================================================
void ESXProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // ---- audio input (part 16) must be captured before the output is cleared: both share channels
    bool haveInput = false;
    if (getBusCount (true) > 0 && getBus (true, 0)->isEnabled())
    {
        auto in = getBusBuffer (buffer, true, 0);
        if (inBuf.getNumSamples() < n) inBuf.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            inBuf.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, n);
        haveInput = true;
    }
    buffer.clear();

    auto mainBus = getBusBuffer (buffer, false, 0);
    const bool haveIndiv = getBusCount (false) > 1 && getBus (false, 1)->isEnabled();
    juce::AudioBuffer<float> indivBus;
    if (haveIndiv) indivBus = getBusBuffer (buffer, false, 1);

    for (auto& b : fxBus)
    {
        if (b.getNumSamples() < n) b.setSize (2, n, false, false, true);
        b.clear();
    }

    // ---- host / transport
    const bool hostSync = *hostSyncP > 0.5f;
    bool hostPlaying = false, haveBpm = false, havePpq = false;
    double hostBpm = 120.0, hostPpq = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm()) { hostBpm = *b; haveBpm = hostBpm > 1.0; }
            if (auto q = pos->getPpqPosition()) { hostPpq = *q; havePpq = hostPpq >= 0.0; }
        }

    const bool followHost = hostSync && hostPlaying && havePpq;
    const bool running = followHost || internalPlay.load();
    {
        const auto& pat = bank[(size_t) currentPattern.load()];
        const bool extOn = extClockP->load() > 0.5f && extTickPeriod > 0.0;
        bpm = (followHost && haveBpm) ? hostBpm : (extOn ? extBpmEstimate : (double) pat.tempoX10.load() / 10.0);
    }
    currentBpm.store (bpm);
    updateStepRate();

    {   // pad events from the GUI
        const auto scope = padFifo.read (padFifo.getNumReady());
        scope.forEach ([&] (int i) { handlePad (padEvents[i].part, padEvents[i].vel, padEvents[i].on, padEvents[i].note); });
    }

    // ---- block snapshot
    bool anySolo = false;
    for (int p = 0; p < NumParts; ++p) anySolo = anySolo || ptrs[p].solo->load() > 0.5f;
    for (int p = 0; p < NumParts; ++p)
        audible[p] = ptrs[p].mute->load() < 0.5f && (! anySolo || ptrs[p].solo->load() > 0.5f);

    if (running && ! wasRunning)
    {
        const double spb = beatStepsPerBeat[juce::jlimit (0, 3, bank[(size_t) currentPattern.load()].beat.load())];
        startClock (followHost, followHost ? hostPpq * spb : 0.0);
    }
    else if (! running && wasRunning)
    {
        isPlaying.store (false);
        displayStep.store (-1);
        for (auto& P : parts) { P.rollRemaining = 0; P.pending.valid = false; }
        for (auto& r : laneKind) for (auto& k : r) k = 0;
        for (auto& r : fxLaneOn) for (auto& k : r) k = false;
    }
    else if (running && followHost)
    {
        const double spb = beatStepsPerBeat[juce::jlimit (0, 3, bank[(size_t) currentPattern.load()].beat.load())];
        const double hs = hostPpq * spb;
        if (std::abs (hs - stepPos) > 0.75) resyncClock (hs);
    }
    wasRunning = running;

    for (int p = 0; p < NumParts; ++p) refreshTargets (p);

    // ---- render
    float* outL = mainBus.getWritePointer (0);
    float* outR = mainBus.getWritePointer (1);
    float* i3 = haveIndiv ? indivBus.getWritePointer (0) : nullptr;
    float* i4 = haveIndiv ? indivBus.getWritePointer (1) : nullptr;
    const float* inL = haveInput ? inBuf.getReadPointer (0) : nullptr;
    const float* inR = haveInput ? inBuf.getReadPointer (1) : nullptr;

    auto midiIt = midi.begin();
    const double arpInterval = sr * 60.0 / bpm / 4.0;

    for (int i = 0; i < n; ++i)
    {
        extSamplesSinceTick += 1.0;
        if (extSamplesSinceTick > sr) extTickPeriod = 0.0;     // clock stopped
        while (midiIt != midi.end() && (*midiIt).samplePosition <= i)
        {
            handleRealtime ((*midiIt).getMessage());
            handleMidi ((*midiIt).getMessage());
            ++midiIt;
        }

        if (running)
        {
            if (stepPos >= nextEventPos) onStep();
            stepPos += stepsPerSample;
        }
        arpTick (arpInterval);

        for (int p = 0; p < NumParts; ++p)
        {
            auto& P = parts[p];
            auto& q = ptrs[p];
            const auto type = partTypes[p];
            if (type == Accent) continue;

            if (P.pending.valid && --P.pending.delay <= 0)
            {
                const auto pd = P.pending;
                P.pending.valid = false;
                firePart (p, pd.vel, pd.gate, pd.note, pd.tie, pd.step);
                if (pd.roll)
                {
                    const int notes = 2 + juce::jlimit (0, 2, (int) q.rollType->load());
                    P.rollRemaining = notes - 1;
                    P.rollInterval = juce::jmax (16, (int) (stepLenSamples / notes));
                    P.rollTimer = P.rollInterval;
                    P.rollVel = pd.vel;
                    P.rollGate = pd.gate > 0 ? juce::jmin (pd.gate, P.rollInterval - 8) : -1;
                    P.note = pd.note;
                }
                else P.rollRemaining = 0;
            }
            if (P.rollRemaining > 0 && --P.rollTimer <= 0)
            {
                P.rollTimer = P.rollInterval;
                --P.rollRemaining;
                P.rollVel *= 0.88f;
                firePart (p, P.rollVel, P.rollGate, P.note, false, 0);
            }

            const bool isIn = type == AudioIn;
            if (isIn ? ! haveInput : (! P.cur.active && ! P.old.active)) continue;

            for (int m = 0; m < NumMParams; ++m)
                P.sm[m] += (target[p][m] - P.sm[m]) * smCoef;
            P.audGain += ((audible[p] ? 1.0f : 0.0f) - P.audGain) * 0.01f;

            // ---- modulation
            float pitchSemis = isNotePart (p) ? 0.0f : P.sm[MPitch] * (24.0f / 63.0f);
            float e1v = P.sm[MEdit1], e2v = P.sm[MEdit2];
            float cutV = P.sm[MCutoff], lvl = P.sm[MLevel] / 127.0f * 0.6f, pan = P.sm[MPan] / 63.0f;
            const float depth = P.sm[MModDepth] / 63.0f;
            if (std::abs (depth) > 0.001f)
            {
                const float rate = q.modSync->load() > 0.5f
                    ? (float) (bpm / 60.0) / modSyncBeatsFor (P.sm[MModSpeed])
                    : modRateHz (P.sm[MModSpeed]);
                P.modPhase += rate / (float) sr;
                if (P.modPhase >= 1.0f)
                {
                    P.modPhase -= 1.0f;
                    P.shValue = rng.nextFloat() * 2.0f - 1.0f;
                }
                float l = 0.0f;
                switch ((int) q.modType->load())
                {
                    case 0:  l = 2.0f * P.modPhase - 1.0f; break;
                    case 1:  l = P.modPhase < 0.5f ? 1.0f : -1.0f; break;
                    case 2:  l = P.modPhase < 0.5f ? 4.0f * P.modPhase - 1.0f : 3.0f - 4.0f * P.modPhase; break;
                    case 3:  l = P.shValue; break;
                    default: l = P.cur.fenv; break;
                }
                const float mv = l * depth;
                switch ((int) q.modDest->load())
                {
                    case 0:  pitchSemis += mv * 12.0f; break;
                    case 1:  cutV += mv * 63.0f; break;
                    case 2:  lvl *= juce::jmax (0.0f, 1.0f + 0.5f * mv); break;
                    case 4:  e1v += mv * 63.0f; break;
                    case 5:  e2v += mv * 63.0f; break;
                    default: pan += mv; break;
                }
            }

            // ---- filter (EG intensity follows the filter envelope)
            const float egInt = P.sm[MEgInt] / 63.0f;
            cutV = juce::jlimit (0.0f, 127.0f, cutV + egInt * P.cur.fenv * 100.0f);
            FilterCoeffs fc;
            fc.type = juce::jlimit (0, 3, (int) q.fType->load());
            fc.bypass = fc.type == 0 && cutV >= 126.0f && P.sm[MReso] < 1.0f;
            if (! fc.bypass)
            {
                const float f = juce::jlimit (20.0f, (float) sr * 0.45f, cutoffHz (cutV));
                const float g = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
                fc.k = 2.0f - 1.95f * P.sm[MReso] / 127.0f;
                fc.a1 = 1.0f / (1.0f + g * (g + fc.k));
                fc.a2 = g * fc.a1;
                fc.a3 = g * fc.a2;
            }

            float y = 0.0f;
            if (isIn)
            {
                const float x = 0.5f * (inL[i] + inR[i]);
                y = fc.bypass ? x : runFilter (fc, x, P.inIc1, P.inIc2);
            }
            else
            {
                if (isNotePart (p))
                {
                    const float glide = juce::jmax (0.0f, P.sm[MPitch]) / 63.0f;
                    const float coef = glide > 0.02f ? 1.0f - std::exp (-1.0f / ((0.002f + glide * 0.5f) * (float) sr)) : 1.0f;
                    P.noteSemis += (P.targetNote - P.noteSemis) * coef;
                    pitchSemis = P.noteSemis;
                }
                if (P.cur.active)
                {
                    double r;
                    if (type == Synth)
                    {
                        P.cur.edit1 = juce::jlimit (0.0f, 127.0f, e1v);
                        P.cur.edit2 = juce::jlimit (0.0f, 127.0f, e2v);
                        P.cur.drive = P.sm[MDrive] / 127.0f;
                        const double semis = (double) pitchSemis + (double) q.tune->load() / 100.0;
                        r = P.cur.synType == 13 ? P.cur.s->sampleRate / sr * std::exp2 ((semis + P.cur.s->tuneCents / 100.0) / 12.0)
                                                : 261.6256 / sr * std::exp2 (semis / 12.0);
                    }
                    else
                        r = P.cur.s->sampleRate / sr * std::exp2 ((double) (pitchSemis + (type == Keyboard ? P.cur.s->tuneCents / 100.0f : 0.0f)) / 12.0);
                    y += P.cur.process (r, fc);
                }
                if (P.old.active)
                {
                    const double r = P.old.synType >= 0 && P.old.synType < 13 ? 261.6256 / sr * std::exp2 ((double) pitchSemis / 12.0)
                                                                              : P.old.s->sampleRate / sr * std::exp2 ((double) pitchSemis / 12.0);
                    y += P.old.process (r, fc);
                }
            }

            y *= lvl * P.audGain;
            pan = juce::jlimit (-1.0f, 1.0f, pan);
            const float l = y * (pan <= 0.0f ? 1.0f : 1.0f - pan);
            const float r = y * (pan >= 0.0f ? 1.0f : 1.0f + pan);

            if (q.fxSend->load() > 0.5f)
            {
                auto& bus = fxBus[juce::jlimit (0, 2, (int) q.fxSel->load())];
                bus.getWritePointer (0)[i] += l;
                bus.getWritePointer (1)[i] += r;
            }
            else
            {
                const int out = (int) q.out->load();
                if (out == 0 || ! haveIndiv) { outL[i] += l; outR[i] += r; }
                else if (out == 1) i3[i] += 0.5f * (l + r);
                else               i4[i] += 0.5f * (l + r);
            }
        }
    }

    // ---- effects (3 processors, chained according to the pattern's FX CHAIN setting)
    {
        const auto& pat = bank[(size_t) currentPattern.load()];
        const int chain = juce::jlimit (0, 3, pat.fxChain.load());
        for (int k = 0; k < NumFx; ++k)
        {
            const int a = fxLaneOn[k][0] ? (int) fxLaneVal[k][0] : pat.fxA[k].load();
            const int b = fxLaneOn[k][1] ? (int) fxLaneVal[k][1] : pat.fxB[k].load();
            fx[k].process (juce::jlimit (0, 15, pat.fxType[k].load()), a, b,
                           fxBus[k].getWritePointer (0), fxBus[k].getWritePointer (1), n, bpm);

            const bool feedsNext = k < 2 && ((chain == 1) || (chain == 2 && k == 0) || (chain == 3 && k == 1));
            if (feedsNext)
            {
                fxBus[k + 1].addFrom (0, 0, fxBus[k], 0, 0, n);
                fxBus[k + 1].addFrom (1, 0, fxBus[k], 1, 0, n);
            }
            else
            {
                mainBus.addFrom (0, 0, fxBus[k], 0, 0, n);
                mainBus.addFrom (1, 0, fxBus[k], 1, 0, n);
            }
        }
    }

    // ---- master: valve stage, volume, soft clip
    const float drive = 1.0f + *tubeP / 127.0f * 5.0f;
    const float comp = 1.0f / (1.0f + (drive - 1.0f) * 0.35f);
    const float master = *masterP / 127.0f * 1.2f;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            float* d = mainBus.getWritePointer (c);
            float x = d[i];
            if (drive > 1.01f) x = std::tanh (x * drive) * comp;
            x *= master;
            const float ax = std::abs (x);
            if (ax > 0.9f) x = (x < 0.0f ? -1.0f : 1.0f) * (0.9f + 0.1f * std::tanh ((ax - 0.9f) / 0.1f));
            d[i] = x;
        }
    }

    const float pkL = mainBus.getMagnitude (0, 0, n), pkR = mainBus.getMagnitude (1, 0, n);
    meterL.store (juce::jmax (pkL, meterL.load() * 0.9f));
    meterR.store (juce::jmax (pkR, meterR.load() * 0.9f));
    midi.clear();
}

//==============================================================================
// Persistence
namespace
{
void writePatterns (juce::MemoryOutputStream& mo, const Pattern* bank)
{
    mo.writeInt (3);   // version (3: 22 parts + synth accent)
    for (int i = 0; i < NumPatterns; ++i)
    {
        const auto& pat = bank[i];
        const bool empty = pat.isEmpty();
        mo.writeByte (empty ? 0 : 1);
        if (empty) continue;
        mo.writeInt (pat.tempoX10.load());
        mo.writeByte ((char) pat.swing.load());
        mo.writeByte ((char) pat.bars.load());
        mo.writeByte ((char) pat.beat.load());
        mo.writeByte ((char) pat.lastStep.load());
        mo.writeByte ((char) pat.fxChain.load());
        for (int k = 0; k < NumFx; ++k)
        {
            mo.writeByte ((char) pat.fxType[k].load());
            mo.writeByte ((char) pat.fxA[k].load());
            mo.writeByte ((char) pat.fxB[k].load());
        }
        for (auto& a : pat.accent) mo.writeInt ((int) a.load());
        for (auto& a : pat.synAccent) mo.writeInt ((int) a.load());
        for (const auto& pp : pat.parts)
        {
            mo.writeByte (pp.isEmpty() ? 0 : 1);
            if (pp.isEmpty()) continue;
            for (const auto& s : pp.steps) mo.writeInt ((int) s.load());
        }
        int used = 0;
        for (auto& l : pat.lanes) if (l.part.load() >= 0) ++used;
        mo.writeByte ((char) used);
        for (auto& l : pat.lanes)
        {
            if (l.part.load() < 0) continue;
            mo.writeByte ((char) l.part.load());
            mo.writeByte ((char) l.param.load());
            mo.writeByte (l.trigHold.load() ? 1 : 0);
            for (auto& v : l.v) mo.writeFloat (v.load());
        }
    }
}

void readPatterns (juce::MemoryInputStream& mi, Pattern* bank)
{
    const int version = mi.readInt();
    if (version != 2 && version != 3) return;
    const int nParts = version == 2 ? 16 : NumParts;
    for (int i = 0; i < NumPatterns && ! mi.isExhausted(); ++i)
    {
        auto& pat = bank[i];
        pat.clear();
        if (mi.readByte() == 0) continue;
        pat.tempoX10.store (juce::jlimit (200, 3000, mi.readInt()));
        pat.swing.store (juce::jlimit (50, 75, (int) mi.readByte()));
        pat.bars.store (juce::jlimit (1, 8, (int) mi.readByte()));
        pat.beat.store (juce::jlimit (0, 3, (int) mi.readByte()));
        pat.lastStep.store (juce::jlimit (1, 16, (int) mi.readByte()));
        pat.fxChain.store (juce::jlimit (0, 3, (int) mi.readByte()));
        for (int k = 0; k < NumFx; ++k)
        {
            pat.fxType[k].store (juce::jlimit (0, 15, (int) mi.readByte()));
            pat.fxA[k].store (juce::jlimit (0, 127, (int) mi.readByte()));
            pat.fxB[k].store (juce::jlimit (0, 127, (int) mi.readByte()));
        }
        for (auto& a : pat.accent) a.store ((uint32_t) mi.readInt());
        if (version >= 3) for (auto& a : pat.synAccent) a.store ((uint32_t) mi.readInt());
        for (int pi = 0; pi < nParts; ++pi)
        {
            auto& pp = pat.parts[pi];
            if (mi.readByte() == 0) continue;
            for (auto& s : pp.steps) s.store ((uint32_t) mi.readInt());
        }
        const int used = juce::jlimit (0, NumLanes, (int) (uint8_t) mi.readByte());
        for (int l = 0; l < used; ++l)
        {
            auto& lane = pat.lanes[l];
            lane.part.store ((int) mi.readByte());
            lane.param.store ((int) mi.readByte());
            lane.trigHold.store (mi.readByte() != 0);
            for (auto& v : lane.v) v.store (mi.readFloat());
        }
    }
}
}

void ESXProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();

    juce::MemoryOutputStream mo;
    writePatterns (mo, bank.get());
    state.setProperty ("patterns", mo.getMemoryBlock().toBase64Encoding(), nullptr);
    state.setProperty ("curPattern", currentPattern.load(), nullptr);
    state.setProperty ("songMode", songMode.load(), nullptr);
    state.setProperty ("curSong", currentSong.load(), nullptr);

    juce::String songs;
    for (int s = 0; s < NumSongs; ++s)
    {
        if (songLen[s].load() == 0) continue;
        songs << s << "=";
        for (int i = 0; i < songLen[s].load(); ++i)
            songs << songPattern[s][i].load() << ":" << songRepeat[s][i].load() << ",";
        songs << ";";
    }
    state.setProperty ("songs", songs, nullptr);

    juce::String notes;
    for (auto& n : noteMap) notes << n.load() << ",";
    state.setProperty ("noteMap", notes, nullptr);
    {
        juce::String ch = juce::String (midiChKb1.load()) + "," + juce::String (midiChKb2.load()) + "," + juce::String (midiChDrum.load());
        for (auto& c : midiChSynth) ch << "," << c.load();
        state.setProperty ("midiCh", ch, nullptr);
        state.setProperty ("transpose", transpose.load(), nullptr);
        state.setProperty ("midiCc", midiCcEnabled.load(), nullptr);
        juce::String ps;
        for (auto& x : patternSet) ps << x.load() << ",";
        state.setProperty ("patternSet", ps, nullptr);
    }

    for (int p = 0; p < NumParts; ++p)
        if (hasUser[(size_t) p].load() && userPath[p].isNotEmpty())
            state.setProperty ("user" + juce::String (p), userPath[p], nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ESXProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    auto vt = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (vt);

    if (vt.hasProperty ("patterns"))
    {
        juce::MemoryBlock mb;
        mb.fromBase64Encoding (vt.getProperty ("patterns").toString());
        juce::MemoryInputStream mi (mb, false);
        readPatterns (mi, bank.get());
    }
    currentPattern.store (juce::jlimit (0, NumPatterns - 1, (int) vt.getProperty ("curPattern", 0)));
    songMode.store ((bool) vt.getProperty ("songMode", false));
    currentSong.store (juce::jlimit (0, NumSongs - 1, (int) vt.getProperty ("curSong", 0)));

    for (int s = 0; s < NumSongs; ++s) songLen[s].store (0);
    for (auto& songTxt : juce::StringArray::fromTokens (vt.getProperty ("songs").toString(), ";", ""))
    {
        const int s = songTxt.upToFirstOccurrenceOf ("=", false, false).getIntValue();
        if (s < 0 || s >= NumSongs || ! songTxt.contains ("=")) continue;
        int len = 0;
        for (auto& e : juce::StringArray::fromTokens (songTxt.fromFirstOccurrenceOf ("=", false, false), ",", ""))
        {
            if (e.isEmpty() || len >= SongLen) continue;
            songPattern[s][len].store (juce::jlimit (0, NumPatterns - 1, e.upToFirstOccurrenceOf (":", false, false).getIntValue()));
            songRepeat[s][len].store (juce::jlimit (1, 16, e.fromFirstOccurrenceOf (":", false, false).getIntValue()));
            ++len;
        }
        songLen[s].store (len);
    }

    auto notes = juce::StringArray::fromTokens (vt.getProperty ("noteMap").toString(), ",", "");
    for (int p = 0; p < NumParts && p < notes.size(); ++p)
        if (notes[p].isNotEmpty()) noteMap[p].store (juce::jlimit (0, 127, notes[p].getIntValue()));
    auto ch = juce::StringArray::fromTokens (vt.getProperty ("midiCh").toString(), ",", "");
    if (ch.size() >= 3) { midiChKb1.store (ch[0].getIntValue()); midiChKb2.store (ch[1].getIntValue()); midiChDrum.store (ch[2].getIntValue()); }
    for (int k = 0; k < 5 && ch.size() >= 8; ++k) midiChSynth[k].store (juce::jlimit (1, 16, ch[3 + k].getIntValue()));
    transpose.store (juce::jlimit (-24, 24, (int) vt.getProperty ("transpose", 0)));
    midiCcEnabled.store ((bool) vt.getProperty ("midiCc", true));
    {
        auto ps = juce::StringArray::fromTokens (vt.getProperty ("patternSet").toString(), ",", "");
        for (int k = 0; k < 16; ++k) patternSet[k].store (k < ps.size() && ps[k].isNotEmpty() ? juce::jlimit (-1, NumPatterns - 1, ps[k].getIntValue()) : -1);
    }

    for (int p = 0; p < NumParts; ++p)
    {
        const auto path = vt.getProperty ("user" + juce::String (p)).toString();
        if (path.isNotEmpty() && juce::File (path).existsAsFile())
            loadUserSample (p, juce::File (path));
        else
            selectBuiltinSample (p, (int) apvts.getRawParameterValue (pid (p, "sample"))->load());
    }
}

//==============================================================================
void ESXProcessor::loadDemoPattern()
{
    auto& pat = bank[0];
    pat.clear();
    auto set = [&] (Pattern& pt, int part, std::initializer_list<int> steps, int note = 60, int vel = 100, int gate = 0)
    {
        for (int s : steps)
        {
            StepData sd; sd.on = true; sd.vel = vel; sd.note = note; sd.gate = gate;
            pt.parts[part].steps[s].store (packStep (sd));
        }
    };
    set (pat, 0, { 0, 4, 8, 12 }, 36, 112);               // Drum 1 kick punch
    set (pat, 1, { 10 }, 36, 95);                           // Drum 2 kick 808
    set (pat, 2, { 4, 12 }, 36, 105);                       // Drum 3 snare
    set (pat, 3, { 12 }, 36, 100);                          // Drum 4 clap
    set (pat, 5, { 0, 2, 4, 6, 8, 10, 12 }, 36, 90);        // Drum 6A closed hat
    set (pat, 6, { 14 }, 36, 95);                           // Drum 6B open hat (chokes 6A)
    set (pat, 7, { 3, 11 }, 36, 85);                        // Drum 7A tom low
    for (int s : { 0, 3, 6, 10 }) set (pat, 12, { s }, s == 6 ? 46 : 45, 105, 0);   // Keyboard 1 bass
    for (int s : { 2, 7 })        set (pat, 13, { s }, s == 2 ? 64 : 67, 90, 0);    // Keyboard 2 stab
    for (int s : { 0, 8 }) pat.setAccent (s, true);
    pat.tempoX10.store (1200);

    auto& loop = bank[1];
    loop.clear();
    for (int s = 0; s < 16; ++s) set (loop, 9, { s }, 36 + s, 100);                  // Slice: break in order
    set (loop, 10, { 0 }, 60, 90);                                                    // Stretch 1: chord loop over 16 steps
    set (loop, 11, { 0 }, 60, 90);                                                    // Stretch 2: bass loop
    currentPattern.store (0);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ESXProcessor(); }
