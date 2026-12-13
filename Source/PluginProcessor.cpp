#include "PluginProcessor.h"
#ifndef ESX_NO_EDITOR
 #include "PluginEditor.h"
#endif

using namespace esx;

//==============================================================================
ESXProcessor::ESXProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ESX", createLayout()),
      bank (new Pattern[NumPatterns])
{
    for (int i = 0; i < SampleBank::count(); ++i)
        builtin.push_back (SampleBank::generate (i));

    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };

    for (int p = 0; p < NumParts; ++p)
    {
        auto& q = ptrs[p];
        q.level = get (pid (p, "level"));   q.pan = get (pid (p, "pan"));       q.pitch = get (pid (p, "pitch"));
        q.start = get (pid (p, "start"));   q.cutoff = get (pid (p, "cutoff")); q.reso = get (pid (p, "reso"));
        q.ftype = get (pid (p, "ftype"));   q.attack = get (pid (p, "attack")); q.decay = get (pid (p, "decay"));
        q.rev = get (pid (p, "rev"));       q.loop = get (pid (p, "loop"));     q.lfoRate = get (pid (p, "lfo_rate"));
        q.lfoDepth = get (pid (p, "lfo_depth")); q.lfoDest = get (pid (p, "lfo_dest"));
        q.drive = get (pid (p, "drive"));   q.crush = get (pid (p, "crush"));
        q.dsend = get (pid (p, "dsend"));   q.rsend = get (pid (p, "rsend"));
        q.mute = get (pid (p, "mute"));     q.solo = get (pid (p, "solo"));     q.choke = get (pid (p, "choke"));
        q.motion[MLevel] = q.level;   q.motion[MPan] = q.pan;       q.motion[MPitch] = q.pitch;
        q.motion[MCutoff] = q.cutoff; q.motion[MReso] = q.reso;     q.motion[MDecay] = q.decay;
        q.motion[MDelaySend] = q.dsend; q.motion[MReverbSend] = q.rsend;

        const int sampleIdx = (int) *get (pid (p, "sample"));
        activeSample[p].store (builtin[(size_t) juce::jlimit (0, (int) builtin.size() - 1, sampleIdx)].get());
        hasUser[(size_t) p].store (false);
        partFlash[p].store (0.0f);
        for (int m = 0; m < NumMotion; ++m)
            lastNorm[p][m].store (0.5f);

        apvts.addParameterListener (pid (p, "sample"), this);
        for (int m = 0; m < NumMotion; ++m)
            apvts.addParameterListener (pid (p, motionKeys[m]), this);
    }
    for (int m = 0; m < NumMotion; ++m)
        motionRange[m] = apvts.getParameter (pid (0, motionKeys[m]))->getNormalisableRange();

    tempoP = get ("tempo");   swingP = get ("swing");   masterP = get ("master"); hostSyncP = get ("hostsync");
    dlyTimeP = get ("dly_time"); dlyFbP = get ("dly_fb"); dlyRetP = get ("dly_ret");
    rvbSizeP = get ("rvb_size"); rvbDampP = get ("rvb_damp"); rvbRetP = get ("rvb_ret");
    eqLowP = get ("eq_low"); eqMidP = get ("eq_mid"); eqHighP = get ("eq_high");
    compP = get ("comp");    driveP = get ("mdrive");

    for (int i = 0; i < NumSongSlots; ++i) { songPattern[i].store (0); songRepeat[i].store (1); }

    for (int p = 0; p < NumParts; ++p)
        for (int m = 0; m < NumMotion; ++m)
        {
            const float v = ptrs[p].motion[m]->load();
            lastNorm[p][m].store (motionRange[m].convertTo0to1 (v));
            target[p][m] = v;
            parts[p].sm[m] = v;
        }

    loadDemoPattern();
}

ESXProcessor::~ESXProcessor()
{
    for (int p = 0; p < NumParts; ++p)
    {
        apvts.removeParameterListener (pid (p, "sample"), this);
        for (int m = 0; m < NumMotion; ++m)
            apvts.removeParameterListener (pid (p, motionKeys[m]), this);
    }
}

//==============================================================================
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
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ESXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    smCoef = 1.0f - std::exp (-1.0f / (0.004f * (float) sr));
    delayBus.setSize (2, juce::jmax (samplesPerBlock, 64));
    rvbBus.setSize (2, juce::jmax (samplesPerBlock, 64));
    master.prepare (sr);
    for (auto& p : parts)
    {
        p.cur.active = p.old.active = false;
        p.rollRemaining = 0;
    }
    wasRunning = false;
    isPlaying.store (false);
    bpm = *tempoP;
    updateStepRate();
}

//==============================================================================
void ESXProcessor::updateStepRate()
{
    const int res = juce::jlimit (0, 2, bank[(size_t) currentPattern.load()].resolution.load());
    const double spb = resolutionStepsPerBeat[res];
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

void ESXProcessor::triggerPad (int part, float velocity, bool on)
{
    const auto scope = padFifo.write (1);
    scope.forEach ([&] (int i) { padEvents[i] = { part, velocity, on }; });
}

void ESXProcessor::songInsert (int slot)
{
    const int len = songLen.load();
    if (len >= NumSongSlots) return;
    slot = juce::jlimit (0, len, slot);
    for (int i = len; i > slot; --i)
    {
        songPattern[i].store (songPattern[i - 1].load());
        songRepeat[i].store (songRepeat[i - 1].load());
    }
    songPattern[slot].store (currentPattern.load());
    songRepeat[slot].store (1);
    songLen.store (len + 1);
}

void ESXProcessor::songDelete (int slot)
{
    const int len = songLen.load();
    if (slot < 0 || slot >= len) return;
    for (int i = slot; i < len - 1; ++i)
    {
        songPattern[i].store (songPattern[i + 1].load());
        songRepeat[i].store (songRepeat[i + 1].load());
    }
    songLen.store (len - 1);
}

void ESXProcessor::songClear() { songLen.store (0); }

//==============================================================================
// Samples
juce::String ESXProcessor::getPartSampleName (int part) const
{
    if (hasUser[(size_t) part].load()) return userName[part];
    const int idx = juce::jlimit (0, (int) builtin.size() - 1,
                                  (int) apvts.getRawParameterValue (pid (part, "sample"))->load());
    return builtin[(size_t) idx]->name;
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
    const int fade = juce::jmin (64, len);
    for (int i = 0; i < fade; ++i) s->data[(size_t) (len - 1 - i)] *= (float) i / (float) fade;
    s->sampleRate = reader->sampleRate;
    s->name = file.getFileNameWithoutExtension();

    const Sample* raw = s.get();
    {
        const juce::ScopedLock sl (userLock);
        userSamples.push_back (std::move (s));
    }
    userName[part] = raw->name;
    userPath[part] = file.getFullPathName();
    hasUser[(size_t) part].store (true);
    activeSample[part].store (raw);
    return true;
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

    for (int m = 0; m < NumMotion; ++m)
    {
        if (key != motionKeys[m]) continue;
        const float norm = motionRange[m].convertTo0to1 (newValue);
        const int s = displayStep.load();
        if (motionRec.load() && isPlaying.load() && s >= 0)
        {
            auto& pp = bank[(size_t) currentPattern.load()].parts[part];
            if ((pp.motionOn.load() & (1u << m)) == 0)
            {
                for (int i = 0; i < NumSteps; ++i) pp.motion[m][i].store (lastNorm[part][m].load());
                pp.motionOn.fetch_or (1u << m);
            }
            pp.motion[m][s].store (norm);
        }
        lastNorm[part][m].store (norm);
        return;
    }
}

//==============================================================================
void ESXProcessor::refreshTargets (int p)
{
    auto& pp = bank[(size_t) currentPattern.load()].parts[p];
    const uint32_t mo = pp.motionOn.load();
    const bool run = isPlaying.load();
    for (int m = 0; m < NumMotion; ++m)
    {
        float v = ptrs[p].motion[m]->load();
        if (run && (mo & (1u << m)))
            v = motionRange[m].convertFrom0to1 (pp.motion[m][partStep[p]].load());
        target[p][m] = v;
    }
}

void ESXProcessor::triggerPart (int p, float vel, int gateSamples)
{
    const Sample* s = activeSample[p].load();
    if (s == nullptr || s->data.size() < 8 || ! audible[p]) return;

    auto& q = ptrs[p];
    auto& P = parts[p];

    const int g = (int) q.choke->load();
    if (g > 0)
        for (int o = 0; o < NumParts; ++o)
            if (o != p && (int) ptrs[o].choke->load() == g)
                parts[o].cur.release();

    if (! P.cur.active && ! P.old.active)
        for (int m = 0; m < NumMotion; ++m) P.sm[m] = target[p][m];

    if (P.cur.active) { P.old = P.cur; P.old.startFade (sr); }
    P.cur.start (s, vel, q.rev->load() > 0.5f, q.start->load(), q.loop->load() > 0.5f,
                 q.attack->load(), target[p][MDecay], gateSamples, sr);
}

void ESXProcessor::handlePad (int part, float vel, bool on)
{
    if (part < 0 || part >= NumParts) return;
    if (on)
    {
        triggerPart (part, juce::jlimit (0.05f, 1.0f, vel), -1);
        partFlash[part].store (1.0f);
        if (recording.load()) recordStep (part, juce::jlimit (1, 127, (int) (vel * 127.0f)));
    }
    else if (ptrs[part].loop->load() > 0.5f)
        parts[part].cur.release();
}

void ESXProcessor::recordStep (int part, int vel)
{
    if (! isPlaying.load()) return;
    auto& pat = bank[(size_t) currentPattern.load()];
    const int last = juce::jlimit (1, 16, pat.lastStep.load());
    const double frac = stepPos - lastTrigPos;
    const int idx = frac > 0.5 ? (lastTrigStep + 1) % last : lastTrigStep;
    auto& pp = pat.parts[part];
    auto sd = unpackStep (pp.steps[idx].load());
    sd.on = true;
    sd.vel = vel;
    pp.steps[idx].store (packStep (sd));
}

void ESXProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        handlePad (m.getNoteNumber() - 36, m.getFloatVelocity(), true);
    else if (m.isNoteOff())
        handlePad (m.getNoteNumber() - 36, 0.0f, false);
    else if (m.isProgramChange())
        requestPattern (m.getProgramChangeNumber() % NumPatterns);
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (auto& p : parts) { p.cur.release(); p.old.active = false; }
}

//==============================================================================
void ESXProcessor::patternWrap()
{
    if (songMode.load() && songLen.load() > 0)
    {
        const int len = songLen.load();
        songPos = songPos % len;
        if (++songRepeatCounter >= juce::jmax (1, songRepeat[songPos].load()))
        {
            songRepeatCounter = 0;
            songPos = (songPos + 1) % len;
        }
        currentPattern.store (juce::jlimit (0, NumPatterns - 1, songPattern[songPos].load()));
        songPosDisplay.store (songPos);
    }
    else
    {
        const int r = requestedPattern.exchange (-1);
        if (r >= 0) currentPattern.store (r);
    }
}

void ESXProcessor::onStep()
{
    auto* pat = &bank[(size_t) currentPattern.load()];
    int last = juce::jlimit (1, 16, pat->lastStep.load());
    if (stepInPattern >= last)
    {
        patternWrap();
        pat = &bank[(size_t) currentPattern.load()];
        last = juce::jlimit (1, 16, pat->lastStep.load());
        stepInPattern = 0;
        updateStepRate();
    }
    const int s = stepInPattern;

    for (int p = 0; p < NumParts; ++p)
    {
        partStep[p] = s;
        refreshTargets (p);
    }

    for (int p = 0; p < NumParts; ++p)
    {
        auto& pp = pat->parts[p];
        const auto sd = unpackStep (pp.steps[s].load());
        if (! sd.on || ((pp.activeMask.load() >> s) & 1u) == 0) continue;
        if (sd.prob < 100 && rng.nextInt (100) >= sd.prob) continue;

        const int gate = sd.gate > 0 ? juce::jmax (8, (int) (stepLenSamples * (double) sd.gate / 16.0)) : -1;
        const float vel = (float) sd.vel / 127.0f;
        triggerPart (p, vel, gate);
        partFlash[p].store (1.0f);

        auto& P = parts[p];
        if (sd.roll)
        {
            P.rollRemaining = 3;
            P.rollInterval = juce::jmax (16, (int) (stepLenSamples / 4.0));
            P.rollTimer = P.rollInterval;
            P.rollVel = vel;
            P.rollGate = gate > 0 ? juce::jmax (8, P.rollInterval - 8) : -1;
        }
        else
            P.rollRemaining = 0;
    }

    lastTrigStep = s;
    lastTrigPos = nextEventPos;
    displayStep.store (s);
    ++stepInPattern;
    ++linCount;
    nextEventPos = (double) linCount + swingOffset (linCount);
}

void ESXProcessor::resyncClock (double hostStepPos)
{
    linCount = (int64_t) std::ceil (hostStepPos - 1.0e-6);
    stepPos = hostStepPos;
    nextEventPos = (double) linCount + swingOffset (linCount);
    const int last = juce::jlimit (1, 16, bank[(size_t) currentPattern.load()].lastStep.load());
    stepInPattern = (int) (linCount % last);
}

void ESXProcessor::startClock (bool followHost, double hostStepPos)
{
    songPos = 0;
    songRepeatCounter = 0;
    if (songMode.load() && songLen.load() > 0)
    {
        currentPattern.store (juce::jlimit (0, NumPatterns - 1, songPattern[0].load()));
        songPosDisplay.store (0);
    }
    else
    {
        const int r = requestedPattern.exchange (-1);
        if (r >= 0) currentPattern.store (r);
    }

    if (followHost) resyncClock (hostStepPos);
    else
    {
        stepPos = 0.0;
        linCount = 0;
        stepInPattern = 0;
        nextEventPos = 0.0;
    }
    isPlaying.store (true);
}

//==============================================================================
void ESXProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    if (delayBus.getNumSamples() < n)
    {
        delayBus.setSize (2, n, false, false, true);
        rvbBus.setSize (2, n, false, false, true);
    }
    delayBus.clear();
    rvbBus.clear();

    // ---- host / transport
    const double tempoParam = *tempoP;
    swing = (double) *swingP / 100.0;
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
    bpm = (followHost && haveBpm) ? hostBpm : tempoParam;
    currentBpm.store (bpm);

    {   // pad events from the GUI
        const auto scope = padFifo.read (padFifo.getNumReady());
        scope.forEach ([&] (int i) { handlePad (padEvents[i].part, padEvents[i].vel, padEvents[i].on); });
    }

    // ---- per-block param snapshot
    bool anySolo = false;
    for (int p = 0; p < NumParts; ++p) anySolo = anySolo || ptrs[p].solo->load() > 0.5f;
    int ftypeC[NumParts], lfoDestC[NumParts];
    float lfoRateC[NumParts], lfoDepthC[NumParts], driveC[NumParts], crushC[NumParts];
    for (int p = 0; p < NumParts; ++p)
    {
        auto& q = ptrs[p];
        audible[p] = q.mute->load() < 0.5f && (! anySolo || q.solo->load() > 0.5f);
        ftypeC[p] = (int) q.ftype->load();
        lfoDestC[p] = (int) q.lfoDest->load();
        lfoRateC[p] = q.lfoRate->load();
        lfoDepthC[p] = q.lfoDepth->load();
        driveC[p] = q.drive->load();
        crushC[p] = q.crush->load();
    }

    updateStepRate();
    const double spb = resolutionStepsPerBeat[juce::jlimit (0, 2, bank[(size_t) currentPattern.load()].resolution.load())];

    if (running && ! wasRunning)
        startClock (followHost, followHost ? hostPpq * spb : 0.0);
    else if (! running && wasRunning)
    {
        isPlaying.store (false);
        displayStep.store (-1);
        for (auto& P : parts) P.rollRemaining = 0;
    }
    else if (running && followHost)
    {
        const double hs = hostPpq * spb;
        if (std::abs (hs - stepPos) > 0.75) resyncClock (hs);
    }
    wasRunning = running;

    for (int p = 0; p < NumParts; ++p) refreshTargets (p);

    // ---- render
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : outL;
    float* dL = delayBus.getWritePointer (0);
    float* dR = delayBus.getWritePointer (1);
    float* rL = rvbBus.getWritePointer (0);
    float* rR = rvbBus.getWritePointer (1);

    auto midiIt = midi.begin();
    const double twoPi = juce::MathConstants<double>::twoPi;

    for (int i = 0; i < n; ++i)
    {
        while (midiIt != midi.end() && (*midiIt).samplePosition <= i)
        {
            handleMidi ((*midiIt).getMessage());
            ++midiIt;
        }

        if (running)
        {
            if (stepPos >= nextEventPos) onStep();
            stepPos += stepsPerSample;
        }

        float sumL = 0.0f, sumR = 0.0f, sendDL = 0.0f, sendRL = 0.0f;

        for (int p = 0; p < NumParts; ++p)
        {
            auto& P = parts[p];

            if (P.rollRemaining > 0 && --P.rollTimer <= 0)
            {
                P.rollTimer = P.rollInterval;
                --P.rollRemaining;
                P.rollVel *= 0.85f;
                triggerPart (p, P.rollVel, P.rollGate);
            }

            if (! P.cur.active && ! P.old.active) continue;

            for (int m = 0; m < NumMotion; ++m)
                P.sm[m] += (target[p][m] - P.sm[m]) * smCoef;
            P.audGain += ((audible[p] ? 1.0f : 0.0f) - P.audGain) * 0.01f;

            float lvl = P.sm[MLevel], pan = P.sm[MPan], pitch = P.sm[MPitch], cut = P.sm[MCutoff];
            const float reso = P.sm[MReso];

            const int dest = lfoDestC[p];
            if (dest > 0 && lfoDepthC[p] > 0.0f)
            {
                P.lfoPhase += lfoRateC[p] / (float) sr;
                if (P.lfoPhase >= 1.0f) P.lfoPhase -= 1.0f;
                const float lfo = std::sin ((float) twoPi * P.lfoPhase) * lfoDepthC[p];
                if (dest == 1)      pitch += lfo * 12.0f;
                else if (dest == 2) cut *= std::exp2 (lfo * 3.0f);
                else if (dest == 3) pan = juce::jlimit (-1.0f, 1.0f, pan + lfo);
                else if (dest == 4) lvl *= juce::jmax (0.0f, 1.0f + lfo * 0.5f);
            }

            FilterCoeffs fc;
            fc.type = ftypeC[p];
            if (fc.type > 0)
            {
                const float f = juce::jlimit (20.0f, (float) sr * 0.45f, cut);
                const float g = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
                fc.k = 2.0f - 1.95f * reso;
                fc.a1 = 1.0f / (1.0f + g * (g + fc.k));
                fc.a2 = g * fc.a1;
                fc.a3 = g * fc.a2;
            }

            const double pitchMul = std::exp2 ((double) pitch / 12.0);
            float y = 0.0f;
            if (P.cur.active) y += P.cur.process (pitchMul * P.cur.s->sampleRate / sr, fc);
            if (P.old.active) y += P.old.process (pitchMul * P.old.s->sampleRate / sr, fc);

            if (driveC[p] > 0.001f)
            {
                const float k = 1.0f + driveC[p] * 10.0f;
                y = std::tanh (y * k) / std::sqrt (k);
            }
            if (crushC[p] > 0.001f)
            {
                if (--P.holdCounter <= 0)
                {
                    const float bits = 16.0f - 12.0f * crushC[p];
                    const float levels = std::exp2 (bits - 1.0f);
                    P.held = std::round (y * levels) / levels;
                    P.holdCounter = 1 + (int) (crushC[p] * crushC[p] * 15.0f);
                }
                y = P.held;
            }

            y *= lvl * P.audGain;
            const float gl = pan <= 0.0f ? 1.0f : 1.0f - pan;
            const float gr = pan >= 0.0f ? 1.0f : 1.0f + pan;
            sumL += y * gl;
            sumR += y * gr;
            sendDL += y * juce::jlimit (0.0f, 1.0f, P.sm[MDelaySend]);
            sendRL += y * juce::jlimit (0.0f, 1.0f, P.sm[MReverbSend]);
        }

        outL[i] = sumL;
        outR[i] = sumR;
        dL[i] = dR[i] = sendDL;
        rL[i] = rR[i] = sendRL;
    }

    // ---- master section
    MasterFX::Params mp;
    mp.delayBeats = delayBeats[juce::jlimit (0, 5, (int) dlyTimeP->load())];
    mp.delayFb = *dlyFbP;   mp.delayRet = *dlyRetP;
    mp.rvbSize = *rvbSizeP; mp.rvbDamp = *rvbDampP; mp.rvbRet = *rvbRetP;
    mp.eqLow = *eqLowP;     mp.eqMid = *eqMidP;     mp.eqHigh = *eqHighP;
    mp.comp = *compP;       mp.drive = *driveP;     mp.master = *masterP;
    mp.bpm = bpm;
    master.process (buffer, delayBus, rvbBus, n, mp);

    // ---- meters / flashes
    const float pkL = buffer.getMagnitude (0, 0, n);
    const float pkR = buffer.getNumChannels() > 1 ? buffer.getMagnitude (1, 0, n) : pkL;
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
    mo.writeInt (1);   // version
    for (int i = 0; i < NumPatterns; ++i)
    {
        const auto& pat = bank[i];
        const bool empty = pat.isEmpty();
        mo.writeByte (empty ? 0 : 1);
        if (empty) continue;
        mo.writeByte ((char) pat.lastStep.load());
        mo.writeByte ((char) pat.resolution.load());
        for (const auto& pp : pat.parts)
        {
            for (const auto& s : pp.steps) mo.writeInt ((int) s.load());
            mo.writeShort ((short) pp.activeMask.load());
            const uint32_t mo8 = pp.motionOn.load();
            mo.writeByte ((char) mo8);
            for (int m = 0; m < NumMotion; ++m)
                if (mo8 & (1u << m))
                    for (int s = 0; s < NumSteps; ++s) mo.writeFloat (pp.motion[m][s].load());
        }
    }
}

void readPatterns (juce::MemoryInputStream& mi, Pattern* bank)
{
    if (mi.readInt() != 1) return;
    for (int i = 0; i < NumPatterns && ! mi.isExhausted(); ++i)
    {
        auto& pat = bank[i];
        pat.clear();
        if (mi.readByte() == 0) continue;
        pat.lastStep.store (juce::jlimit (1, 16, (int) mi.readByte()));
        pat.resolution.store (juce::jlimit (0, 2, (int) mi.readByte()));
        for (auto& pp : pat.parts)
        {
            for (auto& s : pp.steps) s.store ((uint32_t) mi.readInt());
            pp.activeMask.store ((uint32_t) (uint16_t) mi.readShort());
            const uint32_t mo8 = (uint32_t) (uint8_t) mi.readByte();
            pp.motionOn.store (mo8);
            for (int m = 0; m < NumMotion; ++m)
                if (mo8 & (1u << m))
                    for (int s = 0; s < NumSteps; ++s) pp.motion[m][s].store (mi.readFloat());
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

    juce::String song;
    for (int i = 0; i < songLen.load(); ++i)
        song << songPattern[i].load() << ":" << songRepeat[i].load() << ",";
    state.setProperty ("song", song, nullptr);

    for (int p = 0; p < NumParts; ++p)
        if (hasUser[(size_t) p].load())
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

    songLen.store (0);
    auto entries = juce::StringArray::fromTokens (vt.getProperty ("song").toString(), ",", "");
    for (auto& e : entries)
    {
        if (e.isEmpty() || songLen.load() >= NumSongSlots) continue;
        const int slot = songLen.load();
        songPattern[slot].store (juce::jlimit (0, NumPatterns - 1, e.upToFirstOccurrenceOf (":", false, false).getIntValue()));
        songRepeat[slot].store (juce::jlimit (1, 16, e.fromFirstOccurrenceOf (":", false, false).getIntValue()));
        songLen.store (slot + 1);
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
    auto set = [&] (int part, std::initializer_list<int> steps, int vel = 100)
    {
        for (int s : steps)
        {
            StepData sd; sd.on = true; sd.vel = vel;
            pat.parts[part].steps[s].store (packStep (sd));
        }
    };
    set (0, { 0, 4, 8, 12 }, 115);                       // kick punch
    set (1, { 10 }, 95);                                  // kick 808
    set (2, { 4, 12 }, 110);                              // snare
    set (3, { 12 }, 100);                                 // clap
    set (4, { 0, 2, 4, 6, 8, 10, 12, 14 }, 85);           // closed hat
    set (5, { 14 }, 90);                                  // open hat
    set (8, { 3, 11 }, 80);                               // cowbell
    set (12, { 0, 3, 6, 10 }, 105);                       // sub bass
    set (13, { 0, 6, 12 }, 95);                           // saw bass
    set (14, { 2, 7 }, 90);                               // stab
    set (15, { 1, 5, 9, 13 }, 85);                        // pluck
    { // slight accent on hats via velocity
        StepData sd; sd.on = true; sd.vel = 120;
        for (int s : { 0, 8 }) pat.parts[4].steps[s].store (packStep (sd));
    }
    currentPattern.store (0);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ESXProcessor(); }
