#include "BreakEngine.h"

namespace bc
{
void BreakEngine::prepare (double sampleRate, int, juce::AudioProcessorValueTreeState& apvts,
                           VisualState& v, const SlotBeats& beatsRef, std::atomic<int>& auditionReq)
{
    sr = sampleRate;
    vis = &v;
    slotBeats = &beatsRef;
    auditionRequest = &auditionReq;
    matrix.prepare (apvts);

    auto idx = [this] (const juce::String& id)
    {
        const int i = matrix.indexOf (id);
        jassert (i >= 0);
        return i;
    };

    iAmen = idx ("amen"); iBreak = idx ("break"); iGain = idx ("gain"); iBpm = idx ("bpm");
    iGravity = idx ("gravity"); iSpring = idx ("spring"); iDamping = idx ("damping");
    iAttract = idx ("attract"); iAttractX = idx ("attractX"); iAttractY = idx ("attractY");
    iTurb = idx ("turbulence"); iKick = idx ("kick"); iSpread = idx ("spread");
    iStutter = idx ("stutter"); iTape = idx ("tapestop");
    iTunnel = idx ("tunnel"); iTunnelFreq = idx ("tunnelFreq"); iTunnelFb = idx ("tunnelFb");

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        ph[(size_t) i] = { idx (phId (i, "x")), idx (phId (i, "y")), idx (phId (i, "orbit")), idx (phId (i, "orbitRate")),
                           idx (phId (i, "catch")), idx (phId (i, "density")), idx (phId (i, "jump")), idx (phId (i, "grain")),
                           idx (phId (i, "pitch")), idx (phId (i, "reverse")), idx (phId (i, "level")), idx (phId (i, "pan")),
                           idx (phId (i, "voices")), idx (phId (i, "spray")), idx (phId (i, "width")),
                           idx (phId (i, "z")), idx (phId (i, "zWeight")) };
        phMute[(size_t) i] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (phId (i, "mute")));
        phSolo[(size_t) i] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (phId (i, "solo")));
        phSource[(size_t) i] = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (phId (i, "source")));
    }
    for (int i = 0; i < kNumMacros; ++i) iMacro[(size_t) i] = idx (macroId (i));
    for (int i = 0; i < kNumLfos; ++i)
    {
        iLfoRate[(size_t) i] = idx (lfoId (i, "rate"));
        lfoShape[(size_t) i] = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "shape")));
        lfoSync[(size_t) i]  = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "sync")));
    }

    iWarpPitch = idx ("warpPitch"); iWarpPan = idx ("warpPan"); iWarpLevel = idx ("warpLevel");
    iFilterCutoff = idx ("filterCutoff"); iFilterRes = idx ("filterRes");
    iDrive = idx ("drive"); iDriveTone = idx ("driveTone"); iCrushBits = idx ("crushBits"); iCrushRate = idx ("crushRate");
    iDelayMix = idx ("delayMix"); iDelayFb = idx ("delayFb"); iDelayTone = idx ("delayTone"); iDelayWidth = idx ("delayWidth");
    iReverbMix = idx ("reverbMix"); iReverbSize = idx ("reverbSize"); iReverbDamp = idx ("reverbDamp"); iReverbWidth = idx ("reverbWidth");
    iFxAlgo = idx ("fxAlgo"); iFilterDrive = idx ("filterDrive"); iFilterMix = idx ("filterMix"); iFilterSpread = idx ("filterSpread");
    iDriveBias = idx ("driveBias"); iDriveMix = idx ("driveMix"); iDriveOut = idx ("driveOut"); iCrushMix = idx ("crushMix");
    iTunnelDamp = idx ("tunnelDamp"); iTunnelSpread = idx ("tunnelSpread"); iTapeLength = idx ("tapeLength");
    iDelayLowCut = idx ("delayLowCut"); iDelayWobble = idx ("delayWobble"); iDelayDuck = idx ("delayDuck");
    iReverbPredelay = idx ("reverbPredelay"); iReverbLowCut = idx ("reverbLowCut"); iReverbFreeze = idx ("reverbFreeze");
    driveType = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("driveType"));
    for (int i = 0; i < kNumSamples; ++i)
    {
        iPre[(size_t) i] = idx (smpId (i, "pre"));
        iPost[(size_t) i] = idx (smpId (i, "post"));
        iStart[(size_t) i] = idx (smpId (i, "start"));
        iEnd[(size_t) i] = idx (smpId (i, "end"));
        iPitch[(size_t) i] = idx (smpId (i, "pitch"));
        smpPitchMode[(size_t) i] = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (smpId (i, "pitchMode")));
        trimLo[(size_t) i] = 0.0; trimHi[(size_t) i] = 1.0; pitchF[(size_t) i] = 1.0; varispeed[(size_t) i] = true;
        for (int b = 0; b < kNumFxBlocks; ++b)
            smpFx[(size_t) (i * kNumFxBlocks + b)] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (fxSwitchId ("smp" + juce::String (i + 1), b)));
    }
    for (int i = 0; i < kNumPlayheads; ++i)
        for (int b = 0; b < kNumFxBlocks; ++b)
            phFx[(size_t) (i * kNumFxBlocks + b)] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (fxSwitchId ("ph" + juce::String (i + 1), b)));
    preGain.fill (1.0f);
    firstGainUpdate = true;
    for (int i = 0; i < kNumSamples; ++i)
    {
        smpMute[(size_t) i] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("smp" + juce::String (i + 1) + "_mute"));
        smpSolo[(size_t) i] = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("smp" + juce::String (i + 1) + "_solo"));
    }
    slotAudible.fill (true); headAudible.fill (true);
    slotGain.fill (1.0f); headGain.fill (1.0f);
    filterType = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("filterType"));
    delayTime  = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("delayTime"));
    for (int i = 0; i < kNumLfos; ++i)
    {
        lfoShSrc[(size_t) i]   = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "shSrc")));
        lfoShProbe[(size_t) i] = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "shProbe")));
    }

    quantize = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("quantize"));
    runMode  = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("runMode"));
    noteMode = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("noteMode"));
    snap     = dynamic_cast<juce::AudioParameterBool*>   (apvts.getParameter ("snap"));

    for (auto& h : heads) h.prepare (sr);
    for (auto& r : routes)
    {
        r.chain.prepare (sr);   // allocates the delay and reverb buffers of every route here, never on the audio thread
        r.active = false;
    }
    audition.prepare (juce::jmax (1, (int) (0.004 * sr)));
    std::fill (std::begin (noteToHead), std::end (noteToHead), -1);
    candCount.fill (0);
    locked.fill (false);
    gainSmooth.reset (sr, 0.02);
    gainSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p (iGain)));
    lastTick = LLONG_MIN;
    wasRunning = false;
}

//==============================================================================
int BreakEngine::slotOf (const SampleSet& set, const SampleData* sd) const
{
    for (int i = 0; i < kNumSamples; ++i)
        if (set.slots[(size_t) i].get() == sd) return i;
    return 0;
}

double BreakEngine::syncRate (const SampleSet& set, const SampleData& sd) const
{
    // Source samples per output sample, so that the sample's beats last that many beats at bpmNow
    const int b = juce::jlimit (1, 64, (*slotBeats)[(size_t) slotOf (set, &sd)].load());
    const double loopSeconds = (double) b * 60.0 / juce::jmax (1.0, bpmNow);
    return (double) sd.length() / (loopSeconds * sr);
}

void BreakEngine::updateSlotPlay (const SampleSet* set)
{
    for (int i = 0; i < kNumSamples; ++i)
    {
        const auto k = (size_t) i;
        double a = p (iStart[k]) * 0.01, b = p (iEnd[k]) * 0.01;
        if (b < a) std::swap (a, b);
        constexpr double minSpan = 0.01;   // at least 1 % of the file stays playable
        if (b - a < minSpan) { b = juce::jmin (1.0, a + minSpan); a = b - minSpan; }
        trimLo[k] = a; trimHi[k] = b;
        const auto* sd = set != nullptr ? set->get (i) : nullptr;
        const double len = sd != nullptr ? (double) sd->length() : 0.0;
        trimLoS[k] = a * len; trimHiS[k] = b * len;
        pitchF[k] = std::pow (2.0, (double) p (iPitch[k]) / 12.0);
        varispeed[k] = smpPitchMode[k]->getIndex() == 0;
    }
}

double BreakEngine::loopBeatsOf (int slot) const
{
    // Beats = the length of the whole file. The trim keeps the tempo, so the loop is the trimmed share of it.
    // Varispeed: pitch also changes the speed, so -12 st = twice as long. Keep length: the pitch does not change it.
    const auto k = (size_t) juce::jlimit (0, kNumSamples - 1, slot);
    const double beats = (double) juce::jlimit (1, 64, (*slotBeats)[k].load());
    const double l = beats * (trimHi[k] - trimLo[k]) / (varispeed[k] ? pitchF[k] : 1.0);
    return juce::jmax (1.0 / 64.0, l);
}

const SampleData* BreakEngine::sequenceSample (const SampleSet& set, int playhead) const
{
    const int source = phSource[(size_t) playhead]->getIndex();   // 0 = All
    if (source > 0)
        if (auto* sd = set.get (source - 1))
            return sd;
    // All: the first sample that is heard (solo / mute), else the first loaded one
    for (int i = 0; i < kNumSamples; ++i)
        if (set.get (i) != nullptr && slotAudible[(size_t) i])
            return set.get (i);
    const int first = set.firstUsed();
    return first >= 0 ? set.get (first) : nullptr;
}

//==============================================================================
void BreakEngine::updateSoloMute (const SampleSet* set, int len)
{
    bool anySampleSolo = false, anyHeadSolo = false;
    for (int i = 0; i < kNumSamples; ++i)
        anySampleSolo = anySampleSolo || (smpSolo[(size_t) i]->get() && set != nullptr && set->get (i) != nullptr);
    for (int i = 0; i < kNumPlayheads; ++i)
        anyHeadSolo = anyHeadSolo || phSolo[(size_t) i]->get();

    for (int i = 0; i < kNumSamples; ++i)
        slotAudible[(size_t) i] = ! smpMute[(size_t) i]->get() && (! anySampleSolo || smpSolo[(size_t) i]->get())
                                  && p (iPre[(size_t) i]) > -35.9f;   // Pre at -36 dB = off, like mute
    for (int i = 0; i < kNumPlayheads; ++i)
        headAudible[(size_t) i] = ! phMute[(size_t) i]->get() && (! anyHeadSolo || phSolo[(size_t) i]->get());

    // Linear gain ramps (about 3 ms from 0 to 1), so solo / mute do not click.
    // The first chunk after prepare starts at the target (a sample muted in a saved session must not blip).
    const float maxStep = firstGainUpdate ? 1.0f : (float) len / 128.0f;
    if (firstGainUpdate)
    {
        for (int i = 0; i < kNumSamples; ++i)
        {
            preGain[(size_t) i]  = dbToGainOrSilent (p (iPre[(size_t) i]));
            slotGain[(size_t) i] = slotAudible[(size_t) i] ? 1.0f : 0.0f;
        }
        for (int h = 0; h < kNumPlayheads; ++h)
            headGain[(size_t) h] = headAudible[(size_t) h] ? 1.0f : 0.0f;
    }
    firstGainUpdate = false;
    std::array<float, kNumSamples> s0 {}, s1 {};
    for (int i = 0; i < kNumSamples; ++i)
    {
        // Mute / solo ramp, times the Pre level (ramped from the last chunk's value)
        const float pre0 = preGain[(size_t) i];
        const float preDb = p (iPre[(size_t) i]);
        preGain[(size_t) i] = dbToGainOrSilent (preDb);
        s0[(size_t) i] = slotGain[(size_t) i] * pre0;
        const float target = slotAudible[(size_t) i] ? 1.0f : 0.0f;
        slotGain[(size_t) i] += juce::jlimit (-maxStep, maxStep, target - slotGain[(size_t) i]);
        s1[(size_t) i] = slotGain[(size_t) i] * preGain[(size_t) i];
        auditionGains.start[i] = pre0;
        auditionGains.end[i] = preGain[(size_t) i];
    }
    for (int h = 0; h < kNumPlayheads; ++h)
    {
        const float h0 = headGain[(size_t) h];
        const float target = headAudible[(size_t) h] ? 1.0f : 0.0f;
        headGain[(size_t) h] += juce::jlimit (-maxStep, maxStep, target - headGain[(size_t) h]);
        for (int i = 0; i < kNumSamples; ++i)
        {
            chunkGains[(size_t) h].start[i] = s0[(size_t) i] * h0;
            chunkGains[(size_t) h].end[i]   = s1[(size_t) i] * headGain[(size_t) h];
        }
    }
}

void BreakEngine::updateFxMasks()
{
    for (int i = 0; i < kNumSamples; ++i)
    {
        int m = 0;
        for (int b = 0; b < kNumFxBlocks; ++b)
            if (smpFx[(size_t) (i * kNumFxBlocks + b)]->get()) m |= 1 << b;
        sampleMask[(size_t) i] = m;
    }
    for (int i = 0; i < kNumPlayheads; ++i)
    {
        int m = 0;
        for (int b = 0; b < kNumFxBlocks; ++b)
            if (phFx[(size_t) (i * kNumFxBlocks + b)]->get()) m |= 1 << b;
        headMask[(size_t) i] = m;
    }
}

int BreakEngine::routeFor (int slot, int mask, int len)
{
    for (int r = 0; r < kMaxRoutes; ++r)
        if (routes[(size_t) r].active && routes[(size_t) r].slot == slot && routes[(size_t) r].mask == mask)
            return r;

    for (int r = 0; r < kMaxRoutes; ++r)
    {
        auto& rt = routes[(size_t) r];
        if (rt.active) continue;
        rt.chain.reset (sr, (int) std::lround (p (iFxAlgo)));   // clears the old state, no allocation
        rt.active = true;
        rt.slot = slot;
        rt.mask = mask;
        rt.silentSec = 0.0f;
        rt.postGain = dbToGainOrSilent (p (iPost[(size_t) slot]));
        std::fill (rt.L, rt.L + len, 0.0f);
        std::fill (rt.R, rt.R + len, 0.0f);
        return r;
    }

    // Pool full: share a route of the same sample (or any route). Rare: needs more than 10 combinations at once.
    routeOverflow = true;
    for (int r = 0; r < kMaxRoutes; ++r)
        if (routes[(size_t) r].slot == slot) return r;
    return 0;
}

FxChain::Settings BreakEngine::fxSettings() const
{
    FxChain::Settings s;
    s.algo = (int) std::lround (p (iFxAlgo));
    s.filterType = filterType->getIndex();
    s.filterCutoff = p (iFilterCutoff); s.filterRes = p (iFilterRes); s.filterDrive = p (iFilterDrive);
    s.filterMix = p (iFilterMix); s.filterSpread = p (iFilterSpread);
    s.drive = { p (iDrive), p (iDriveTone), p (iDriveBias), p (iDriveMix), p (iDriveOut), driveType->getIndex(),
                p (iCrushBits), p (iCrushRate), p (iCrushMix) };
    s.tunnel = p (iTunnel); s.tunnelFreq = p (iTunnelFreq); s.tunnelFb = p (iTunnelFb);
    s.tunnelDamp = p (iTunnelDamp); s.tunnelSpread = p (iTunnelSpread);
    s.delay = { p (iDelayMix), (float) delayTimeBeats (delayTime->getIndex()), p (iDelayFb), p (iDelayTone), p (iDelayWidth),
                p (iDelayLowCut), p (iDelayWobble), p (iDelayDuck), bpmNow };
    s.reverb = { p (iReverbMix), p (iReverbSize), p (iReverbDamp), p (iReverbWidth), p (iReverbPredelay), p (iReverbLowCut), p (iReverbFreeze) };
    return s;
}

//==============================================================================
void BreakEngine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, SampleSet* set, const HostTime& host)
{
    out.clear();
    const int n = out.getNumSamples();
    float* L = out.getWritePointer (0);
    float* R = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;
    float monoR[kChunk];

    if (set != lastSet)
    {
        // New sample pool: keep voices whose sample is still there, cut the rest.
        for (auto& h : heads)
            if (set != nullptr) h.dropMissing (*set);
            else                h.stop();
        candCount.fill (0);
        lastSet = set;
    }

    // Transport mode needs a host transport. Without one (standalone app, test) it runs freely.
    int mode = runMode->getIndex();
    if (mode == 1 && ! host.hasPpq)
        mode = 0;
    if (mode == 1 && host.playing)
        beatPos = host.ppq;

    auto midiIt = midi.begin();

    for (int start = 0; start < n; start += kChunk)
    {
        const int len = juce::jmin (kChunk, n - start);
        const double dt = len / sr;

        for (; midiIt != midi.end() && (*midiIt).samplePosition < start + len; ++midiIt)
            handleMidi ((*midiIt).getMessage(), set);

        computeSources (dt, set);
        matrix.compute (src);
        bpmNow = host.hasBpm ? host.bpm : (double) p (iBpm);
        updateSlotPlay (set);
        updateSoloMute (set, len);

        // Audition: a click on a point plays its grain once, at its own pitch
        if (const int a = auditionRequest->exchange (-1); a >= 0 && set != nullptr && a < (int) set->points.size())
        {
            const auto& pt = set->points[(size_t) a];
            if (auto* sd = set->get (pt.sample))
            {
                GrainStart g;
                g.sample = sd; g.slot = pt.sample; g.pos = pt.start; g.rate = sd->sampleRate / sr * pitchF[(size_t) pt.sample];
                g.lo = trimLoS[(size_t) pt.sample]; g.hi = trimHiS[(size_t) pt.sample];
                g.gate = (int) (0.35 * sr); g.amp = 1.0f;
                audition.trigger (g);
                vis->auditionPt.store (a);
            }
        }

        const bool running = mode == 0 ? true : (mode == 1 ? host.playing : heldNotes > 0);
        const bool hasCloud = set != nullptr && ! set->points.empty();

        if (hasCloud)
        {
            stepPhysics (*set, (float) dt);
            updateProbes (*set, (float) dt);

            if (running)
            {
                const double div = quantizeBeats (quantize->getIndex());
                const auto tick = (long long) std::floor (beatPos / div + 1.0e-9);
                if (! wasRunning || tick != lastTick)
                {
                    lastTick = tick;
                    onTick (*set, (double) tick * div);
                }
                beatPos += dt * bpmNow / 60.0;
            }
            else if (wasRunning)
            {
                for (int i = 0; i < kNumPlayheads; ++i)
                    if (! locked[(size_t) i]) heads[(size_t) i].stop();
                tapeActive = false;
                tapeMul = 1.0f;
            }
        }
        wasRunning = running && hasCloud;

        if (tapeActive)
            tapeMul = juce::jmax (0.0f, tapeMul - (float) (dt * bpmNow / 60.0) / juce::jmax (0.25f, p (iTapeLength)));

        // Render
        float* l = L + start;
        float* r = R != nullptr ? R + start : monoR;
        if (R == nullptr) std::fill (monoR, monoR + len, 0.0f);

        // 1. Voices render into their effect route: one route per (sample slot, effect switches)
        updateFxMasks();
        for (auto& rt : routes)
        {
            rt.used = false;
            if (rt.active) { std::fill (rt.L, rt.L + len, 0.0f); std::fill (rt.R, rt.R + len, 0.0f); }
        }

        for (int i = 0; i < kNumPlayheads; ++i)
        {
            auto& h = heads[(size_t) i];
            if (! h.isActive()) continue;
            RouteTable table;
            const int bits = h.slotsInUse();
            for (int sl = 0; sl < kNumSamples; ++sl)
            {
                if ((bits & (1 << sl)) == 0) continue;
                auto& rt = routes[(size_t) routeFor (sl, sampleMask[(size_t) sl] & headMask[(size_t) i], len)];
                rt.used = true;
                table.L[sl] = rt.L;
                table.R[sl] = rt.R;
            }
            h.render (table, len, p (ph[(size_t) i].level), p (ph[(size_t) i].pan), p (ph[(size_t) i].width), tapeMul,
                      chunkGains[(size_t) i]);
        }

        if (audition.isActive())
        {
            const int sl = slotOfSample (set, audition.currentSample());
            auto& rt = routes[(size_t) routeFor (sl, sampleMask[(size_t) sl], len)];
            rt.used = true;
            RouteTable table;
            table.L[sl] = rt.L;
            table.R[sl] = rt.R;
            audition.render (table, len, 1.0f, 0.0f, 0.0f, 1.0f, auditionGains);
        }
        else if (vis->auditionPt.load() >= 0)
        {
            vis->auditionPt.store (-1);
        }

        // 2. Each route runs its own effect chain (FX Algo order, with its switched-off blocks skipped),
        //    then its sample's Post level, and is added to the output.
        //    A route that gets no grains keeps running until its tails are silent for 2 s.
        auto settings = fxSettings();
        for (auto& rt : routes)
        {
            if (! rt.active) continue;
            settings.enabledMask = rt.mask;
            rt.chain.process (rt.L, rt.R, len, settings);

            const float postDb = p (iPost[(size_t) rt.slot]);
            const float post1 = dbToGainOrSilent (postDb);
            const float step = (post1 - rt.postGain) / (float) len;
            float g = rt.postGain, peakR = 0.0f;
            for (int s = 0; s < len; ++s)
            {
                g += step;
                l[s] += rt.L[s] * g;
                r[s] += rt.R[s] * g;
                peakR = juce::jmax (peakR, std::abs (rt.L[s]), std::abs (rt.R[s]));
            }
            rt.postGain = post1;

            if (rt.used || peakR > 1.0e-5f) rt.silentSec = 0.0f;
            else                            rt.silentSec += (float) dt;
            if (rt.silentSec > 2.0f) rt.active = false;
        }

        gainSmooth.setTargetValue (juce::Decibels::decibelsToGain (p (iGain)));
        float peak = 0.0f;
        for (int s = 0; s < len; ++s)
        {
            const float g = gainSmooth.getNextValue();
            l[s] *= g; r[s] *= g;
            peak = juce::jmax (peak, std::abs (l[s]), std::abs (r[s]));
        }
        if (R == nullptr)
            for (int s = 0; s < len; ++s) l[s] = 0.5f * (l[s] + r[s]);

        envFollow = juce::jmax (peak, envFollow * std::exp (-(float) dt / 0.15f));
    }

    publish (set);
}

//==============================================================================
void BreakEngine::handleMidi (const juce::MidiMessage& m, SampleSet* set)
{
    if (m.isNoteOn())
    {
        velocity = m.getFloatVelocity();
        noteNorm = (float) m.getNoteNumber() / 127.0f;

        if (runMode->getIndex() == 2 && heldNotes == 0)
        {
            beatPos = 0.0;
            wasRunning = false; // forces a tick at the next chunk
        }
        ++heldNotes;

        // Notes from C1 (36) up play slices of the playhead's sample directly.
        //   Trigger: the playhead jumps to the slice once, then follows the grid again.
        //   Hold:    the playhead stays on that slice (ignores the grid and the cloud) while the key is held.
        const int nm = noteMode->getIndex();
        if (set != nullptr && m.getNoteNumber() >= 36 && nm > 0)
        {
            int h = -1;
            for (int k = 0; k < kNumPlayheads; ++k)
            {
                const int c = (rrHead + k) % kNumPlayheads;
                if (p (ph[(size_t) c].level) > 0.001f && ! locked[(size_t) c]) { h = c; break; }
            }
            if (h < 0) h = 0;

            if (auto* sd = sequenceSample (*set, h); sd != nullptr && ! sd->onsets.empty())
            {
                rrHead = (h + 1) % kNumPlayheads;
                const int slice = (m.getNoteNumber() - 36) % (int) sd->onsets.size();
                triggerPlayhead (h, *set, sd, (double) sd->onsets[(size_t) slice], true, false);
                if (nm == 2)
                {
                    locked[(size_t) h] = true;
                    noteToHead[m.getNoteNumber()] = h;
                }
            }
        }
    }
    else if (m.isNoteOff())
    {
        heldNotes = juce::jmax (0, heldNotes - 1);
        const int h = noteToHead[m.getNoteNumber()];
        if (h >= 0) { locked[(size_t) h] = false; noteToHead[m.getNoteNumber()] = -1; }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        heldNotes = 0;
        locked.fill (false);
        std::fill (std::begin (noteToHead), std::end (noteToHead), -1);
    }
    else if (m.isController())
    {
        const float v = (float) m.getControllerValue() / 127.0f;
        switch (m.getControllerNumber())
        {
            case 1:  modWheel = v; break;
            case 20: cc[0] = v; break;
            case 21: cc[1] = v; break;
            case 22: cc[2] = v; break;
            case 23: cc[3] = v; break;
            default: break;
        }
    }
    else if (m.isChannelPressure()) aftertouch = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())      aftertouch = (float) m.getAfterTouchValue() / 127.0f;
    else if (m.isPitchWheel())      pitchBend = (float) m.getPitchWheelValue() / 16383.0f;
}

//==============================================================================
float BreakEngine::cloudSample (int shSource, int probe, const SampleSet* set) const
{
    probe = juce::jlimit (0, kNumPlayheads - 1, probe);
    const bool hasPoint = set != nullptr && candCount[(size_t) probe] > 0;
    const CloudPoint* pt = hasPoint ? &set->points[(size_t) cands[(size_t) probe][0]] : nullptr;

    switch (shSource)
    {
        case ShCaughtX:     return pt ? pt->x : -1.0f;
        case ShCaughtY:     return pt ? pt->y : -1.0f;
        case ShCaughtZ:     return pt ? pt->z : -1.0f;
        case ShCaughtSpeed: return pt ? juce::jlimit (0.0f, 1.0f, 3.0f * std::sqrt (pt->vx * pt->vx + pt->vy * pt->vy + pt->vz * pt->vz)) : -1.0f;
        case ShProbeX:      return probeX[(size_t) probe];
        case ShProbeY:      return probeY[(size_t) probe];
        case ShEnergy:      return cloudEnergy;
        default:            return -1.0f;
    }
}

void BreakEngine::computeSources (double dt, const SampleSet* set)
{
    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& lfo = lfos[(size_t) l];
        const int sync = lfoSync[(size_t) l]->getIndex();
        const int shSrc = lfoShSrc[(size_t) l]->getIndex();
        const bool randomHold = shSrc == ShRandom;
        const bool wrapped = sync > 0 ? lfo.setPhase (beatPos / lfoSyncBeats (sync), randomHold)
                                      : lfo.advance (dt, p (iLfoRate[(size_t) l]), randomHold);

        // Cloud-driven S&H: on each new cycle, hold a value read from the cloud (0..1 -> -1..1).
        // If the probe holds no point, the value from the last cycle stays.
        if (wrapped && ! randomHold)
        {
            const float v = cloudSample (shSrc, lfoShProbe[(size_t) l]->getIndex(), set);
            lfo.hold (v >= 0.0f ? v * 2.0f - 1.0f : lfo.heldValue());
        }
        src[SrcLfo1 + l] = lfo.value (lfoShape[(size_t) l]->getIndex());
    }

    for (int m = 0; m < kNumMacros; ++m)
        src[SrcMacro1 + m] = p (iMacro[(size_t) m]);

    src[SrcVelocity]    = velocity;
    src[SrcNote]        = noteNorm;
    src[SrcModWheel]    = modWheel;
    src[SrcAftertouch]  = aftertouch;
    src[SrcPitchBend]   = pitchBend;
    for (int c = 0; c < 4; ++c) src[SrcCcA + c] = cc[c];
    src[SrcRandom]      = randomValue;
    src[SrcEnvFollow]   = juce::jlimit (0.0f, 1.0f, envFollow);
    src[SrcCloudEnergy] = cloudEnergy;
    src[SrcCentroidX]   = centroidX;
    src[SrcCentroidY]   = centroidY;
    src[SrcCollisions]  = juce::jlimit (0.0f, 1.0f, collisionRate / 60.0f);
    src[SrcProbe1X]     = probeX[0];
    src[SrcProbe1Y]     = probeY[0];
}

//==============================================================================
void BreakEngine::stepPhysics (SampleSet& set, float dt)
{
    const float g = p (iGravity), k = p (iSpring), att = p (iAttract);
    const float ax = p (iAttractX), ay = p (iAttractY), turb = p (iTurb), spread = p (iSpread);
    const float dampMul = std::exp (-p (iDamping) * dt);
    const float glowMul = std::exp (-4.0f * dt);
    physTime += dt;
    const auto t = (float) std::fmod (physTime, 1000.0);

    float sumV = 0, sx = 0, sy = 0;
    for (auto& pt : set.points)
    {
        const float hx = 0.5f + (pt.hx - 0.5f) * spread;
        const float hy = 0.5f + (pt.hy - 0.5f) * spread;

        float forceX = k * (hx - pt.x);
        float forceY = k * (hy - pt.y) - 2.0f * g;
        float forceZ = k * (pt.hz - pt.z);

        if (std::abs (att) > 1.0e-6f)
        {
            const float dx = ax - pt.x, dy = ay - pt.y;
            const float inv = att * 0.2f / (dx * dx + dy * dy + 0.01f);
            forceX += dx * inv;
            forceY += dy * inv;
        }
        if (turb > 0.0f)
        {
            forceX += turb * std::sin (pt.y * 9.0f + t * 1.3f + pt.z * 4.0f);
            forceY += turb * std::cos (pt.x * 7.0f - t * 0.9f);
            forceZ += turb * 0.5f * std::sin ((pt.x + pt.y) * 5.0f + t);
        }

        pt.vx = (pt.vx + forceX * dt) * dampMul;
        pt.vy = (pt.vy + forceY * dt) * dampMul;
        pt.vz = (pt.vz + forceZ * dt) * dampMul;
        pt.x += pt.vx * dt; pt.y += pt.vy * dt; pt.z += pt.vz * dt;

        auto bounce = [] (float& pos, float& vel)
        {
            if (pos < 0.0f) { pos = 0.0f; vel = -vel * 0.5f; }
            if (pos > 1.0f) { pos = 1.0f; vel = -vel * 0.5f; }
        };
        bounce (pt.x, pt.vx); bounce (pt.y, pt.vy); bounce (pt.z, pt.vz);

        pt.glow *= glowMul;
        sumV += pt.vx * pt.vx + pt.vy * pt.vy + pt.vz * pt.vz;
        sx += pt.x; sy += pt.y;
    }

    const auto np = (float) set.points.size();
    cloudEnergy = juce::jlimit (0.0f, 1.0f, std::sqrt (sumV / np) * 2.0f);
    centroidX = sx / np;
    centroidY = sy / np;
}

//==============================================================================
void BreakEngine::updateProbes (SampleSet& set, float dt)
{
    collisionsThisStep = 0;
    const float kick = p (iKick);

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        const auto& ix = ph[(size_t) i];
        if (p (ix.level) < 0.001f) { candCount[(size_t) i] = 0; continue; }

        orbitPhase[(size_t) i] += juce::MathConstants<float>::twoPi * p (ix.orbitRate) * dt;
        orbitPhase[(size_t) i] = std::fmod (orbitPhase[(size_t) i], juce::MathConstants<float>::twoPi);
        const float r = p (ix.orbit);
        probeX[(size_t) i] = juce::jlimit (0.0f, 1.0f, p (ix.x) + r * std::cos (orbitPhase[(size_t) i]));
        probeY[(size_t) i] = juce::jlimit (0.0f, 1.0f, p (ix.y) + r * std::sin (orbitPhase[(size_t) i]));
        probeR[(size_t) i] = p (ix.catchR);
        probeZ[(size_t) i] = p (ix.z);
        const float zw = p (ix.zWeight);

        const float px = probeX[(size_t) i], py = probeY[(size_t) i], pz = probeZ[(size_t) i];
        const float r2 = probeR[(size_t) i] * probeR[(size_t) i];
        const int source = phSource[(size_t) i]->getIndex() - 1;   // -1 = all samples

        // Keep the kMaxVoices nearest points inside the catch radius (insertion sort, small K)
        std::array<int, kMaxVoices> best {};
        std::array<float, kMaxVoices> bestD {};
        int count = 0;
        for (int j = 0; j < (int) set.points.size(); ++j)
        {
            const auto& pt = set.points[(size_t) j];
            if (source >= 0 && pt.sample != source) continue;
            if (! slotAudible[(size_t) pt.sample]) continue;   // muted / not soloed samples are not caught
            if (pt.start < trimLoS[(size_t) pt.sample] || pt.start >= trimHiS[(size_t) pt.sample]) continue;   // trimmed out
            const float dx = pt.x - px, dy = pt.y - py, dz = (pt.z - pz) * zw;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= r2) continue;
            if (count == kMaxVoices && d2 >= bestD[kMaxVoices - 1]) continue;

            int pos = count < kMaxVoices ? count++ : kMaxVoices - 1;
            while (pos > 0 && bestD[(size_t) pos - 1] > d2)
            {
                best[(size_t) pos] = best[(size_t) pos - 1];
                bestD[(size_t) pos] = bestD[(size_t) pos - 1];
                --pos;
            }
            best[(size_t) pos] = j;
            bestD[(size_t) pos] = d2;
        }

        if (count > 0)
        {
            const int nearest = best[0];
            auto& pt = set.points[(size_t) nearest];
            const bool isNew = candCount[(size_t) i] == 0 || cands[(size_t) i][0] != nearest;
            if (isNew && pt.glow < 0.25f)
            {
                // New catch of a calm point: push it away from the probe and light it up.
                // The glow doubles as a cooldown (about 0.35 s), so one point is not kicked every chunk.
                const float dx = pt.x - px, dy = pt.y - py;
                const float d = std::sqrt (dx * dx + dy * dy) + 1.0e-4f;
                pt.vx += dx / d * kick * 1.5f;
                pt.vy += dy / d * kick * 1.5f;
                pt.glow = 1.0f;
                ++collisionsThisStep;
            }
            cands[(size_t) i] = best;
            candCount[(size_t) i] = count;
            candAge[(size_t) i] = 0.0f;
        }
        else
        {
            candAge[(size_t) i] += dt;
            if (candAge[(size_t) i] > 0.5f) candCount[(size_t) i] = 0;
        }
    }

    const float inst = (float) collisionsThisStep / juce::jmax (1.0e-6f, dt);
    collisionRate += (inst - collisionRate) * (1.0f - std::exp (-dt / 0.3f));
}

//==============================================================================
void BreakEngine::onTick (SampleSet& set, double tickBeat)
{
    randomValue = rng.nextFloat();

    const float amen = p (iAmen), brk = p (iBreak);
    const double div = quantizeBeats (quantize->getIndex());

    // Tapestop: may start on the last beat of a bar, always ends at the bar start
    // Tapestop: decided at the bar start, starts Tape Length beats before the bar ends, ends at the next bar
    const double inBar = tickBeat - 4.0 * std::floor (tickBeat / 4.0);
    if (inBar < div * 0.5)
    {
        tapeActive = false;
        tapeMul = 1.0f;
        tapeStartInBar = rng.nextFloat() < p (iTape) * (0.5f + 0.5f * brk) ? 4.0 - (double) p (iTapeLength) : 99.0;
    }
    else if (! tapeActive && inBar >= tapeStartInBar - div * 0.5)
    {
        tapeActive = true;
    }
    if (tapeActive) return;

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        if (locked[(size_t) i]) continue;
        const auto& ix = ph[(size_t) i];
        if (p (ix.level) < 0.001f) continue;
        // Density: chance to retrigger on this tick. A playhead that plays nothing always starts.
        if (heads[(size_t) i].isActive() && rng.nextFloat() > p (ix.density)) continue;

        const SampleData* seq = sequenceSample (set, i);
        if (seq == nullptr) continue;

        // The sequence walks through the trimmed part. Its length in beats follows trim and pitch (loopBeatsOf).
        const int seqSlot = slotOf (set, seq);
        const double loopBeats = loopBeatsOf (seqSlot);
        double inLoop = std::fmod (tickBeat, loopBeats);
        if (inLoop < 0) inLoop += loopBeats;
        const double seqPos = trimLoS[(size_t) seqSlot] + inLoop / loopBeats * (trimHiS[(size_t) seqSlot] - trimLoS[(size_t) seqSlot]);

        const float jumpProb = juce::jlimit (0.0f, 1.0f, p (ix.jump) * amen);
        const bool jump = candCount[(size_t) i] > 0 && rng.nextFloat() < jumpProb;

        if (jump)
        {
            const auto& pt = set.points[(size_t) cands[(size_t) i][0]];
            if (const SampleData* sd = set.get (pt.sample))
            {
                const double target = snap->get() ? (double) sd->onsets[(size_t) pt.slice] : (double) pt.start;
                triggerPlayhead (i, set, sd, target, false, true);
                continue;
            }
        }
        triggerPlayhead (i, set, seq, seqPos, true, true);
    }
}

//==============================================================================
void BreakEngine::triggerPlayhead (int i, SampleSet& set, const SampleData* sd, double target, bool fromSequence, bool allowFx)
{
    const auto& ix = ph[(size_t) i];
    const float brk = p (iBreak);
    const double div = quantizeBeats (quantize->getIndex());
    const int numVoices = juce::jlimit (1, kMaxVoices, (int) std::lround (p (ix.voices)));
    const float spray = p (ix.spray);
    const float grainMs = p (ix.grain);
    const int gate = grainMs >= 995.0f ? INT_MAX : juce::jmax (64, (int) (grainMs * 0.001f * sr));
    const float amp = 1.0f / std::sqrt ((float) numVoices);

    // Which position does each voice play?
    //  voice 0 = the target (the sequence position, or the nearest caught point)
    //  voice k = the next caught points, so one tick layers several sounds.
    //            If the probe holds fewer points, the voice doubles the target with spray.
    const int count = candCount[(size_t) i];
    const int firstCand = fromSequence ? 0 : 1;

    const float warpPitch = p (iWarpPitch), warpPan = p (iWarpPan), warpLevel = p (iWarpLevel), spreadP = p (iSpread);

    for (int v = 0; v < numVoices; ++v)
    {
        const SampleData* vs = sd;
        double vpos = target;
        int pointIdx = -1;

        if (v > 0)
        {
            const int c = firstCand + v - 1;
            if (c < count)
            {
                pointIdx = cands[(size_t) i][(size_t) c];
                const auto& pt = set.points[(size_t) pointIdx];
                if (auto* s = set.get (pt.sample))
                {
                    vs = s;
                    vpos = snap->get() ? (double) s->onsets[(size_t) pt.slice] : (double) pt.start;
                }
            }
        }
        if (pointIdx < 0)
            pointIdx = set.pointAt (slotOf (set, vs), vpos);   // the grain that this position plays

        // Warp: the point's displacement from home changes how it sounds.
        float warpSemis = 0.0f, panOffset = 0.0f, levelMul = 1.0f;
        if (pointIdx >= 0)
        {
            const auto& pt = set.points[(size_t) pointIdx];
            const float hy = 0.5f + (pt.hy - 0.5f) * spreadP;
            const float hx = 0.5f + (pt.hx - 0.5f) * spreadP;
            warpSemis = warpPitch * (pt.y - hy) * 48.0f;
            panOffset = juce::jlimit (-1.0f, 1.0f, warpPan * (pt.x - hx) * 4.0f);
            levelMul = juce::jlimit (0.0f, 2.0f, 1.0f + warpLevel * (pt.z - pt.hz) * 4.0f);
        }

        const int vslot = slotOf (set, vs);
        double rate = syncRate (set, *vs) * pitchF[(size_t) vslot];   // sample Pitch (both modes change the grain pitch)
        const double tickSrc = div * 60.0 / juce::jmax (1.0, bpmNow) * sr * rate; // source samples in one tick at 1x

        if (spray > 0.0f && (v > 0 || numVoices == 1))
            vpos += (rng.nextFloat() * 2.0f - 1.0f) * spray * tickSrc * 2.0;

        float semis = p (ix.pitch) + warpSemis;
        bool reverse = false;
        double loopLen = 0.0;

        if (allowFx)
        {
            if (rng.nextFloat() < brk * 0.25f)
                semis += (float) (rng.nextInt (3) - 1) * 12.0f * brk;
            reverse = rng.nextFloat() < juce::jlimit (0.0f, 1.0f, p (ix.reverse) * (0.5f + brk));
            if (rng.nextFloat() < juce::jlimit (0.0f, 1.0f, p (iStutter) * (0.5f + brk)))
            {
                static const int divs[] = { 2, 3, 4, 8 };
                loopLen = tickSrc * std::pow (2.0, semis / 12.0) / divs[rng.nextInt (4)];
            }
        }

        rate *= std::pow (2.0, (double) semis / 12.0);
        if (reverse)
        {
            vpos += tickSrc;   // play the same segment backwards
            rate = -rate;
        }

        GrainStart g;
        g.sample = vs;
        g.slot = vslot;
        g.lo = trimLoS[(size_t) vslot];
        g.hi = trimHiS[(size_t) vslot];
        g.pos = vpos;
        g.rate = rate;
        g.gate = gate;
        g.loopLen = loopLen;
        g.amp = amp * levelMul;
        g.panOffset = panOffset;
        g.spread = numVoices > 1 ? ((float) v / (float) (numVoices - 1)) * 2.0f - 1.0f : 0.0f;
        heads[(size_t) i].trigger (v, g);
    }

    heads[(size_t) i].stopFrom (numVoices);
}

//==============================================================================
void BreakEngine::publish (SampleSet* set)
{
    if (vis == nullptr) return;

    if (set != nullptr)
    {
        const int np = juce::jmin ((int) set->points.size(), kMaxCloud);
        constexpr int F = VisualState::pointFields;
        for (int j = 0; j < np; ++j)
        {
            const auto& pt = set->points[(size_t) j];
            vis->pts[(size_t) (j * F + 0)].store (pt.x, std::memory_order_relaxed);
            vis->pts[(size_t) (j * F + 1)].store (pt.y, std::memory_order_relaxed);
            vis->pts[(size_t) (j * F + 2)].store (pt.z, std::memory_order_relaxed);
            vis->pts[(size_t) (j * F + 3)].store (pt.glow, std::memory_order_relaxed);
            vis->pts[(size_t) (j * F + 4)].store ((float) pt.sample, std::memory_order_relaxed);
            const bool inTrim = pt.start >= trimLoS[(size_t) pt.sample] && pt.start < trimHiS[(size_t) pt.sample];
            vis->pts[(size_t) (j * F + 5)].store (inTrim ? 1.0f : 0.0f, std::memory_order_relaxed);
        }
        vis->numPoints.store (np);
    }
    else
    {
        vis->numPoints.store (0);
    }

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        const auto base = (size_t) (i * VisualState::probeFields);
        vis->probes[base + 0].store (probeX[(size_t) i], std::memory_order_relaxed);
        vis->probes[base + 1].store (probeY[(size_t) i], std::memory_order_relaxed);
        vis->probes[base + 2].store (probeR[(size_t) i], std::memory_order_relaxed);
        vis->probes[base + 3].store (p (ph[(size_t) i].level), std::memory_order_relaxed);
        vis->probes[base + 4].store (candCount[(size_t) i] > 0 ? (float) cands[(size_t) i][0] : -1.0f, std::memory_order_relaxed);
        vis->probes[base + 5].store ((float) candCount[(size_t) i], std::memory_order_relaxed);
        vis->probes[base + 6].store (probeZ[(size_t) i], std::memory_order_relaxed);
        vis->headAudible[(size_t) i].store (headAudible[(size_t) i] ? 1 : 0, std::memory_order_relaxed);

        for (int v = 0; v < kMaxVoices; ++v)
        {
            const auto& voice = heads[(size_t) i].voice (v);
            const auto k = (size_t) (i * kMaxVoices + v);
            const auto* sd = voice.currentSample();
            const double pos = voice.position();
            if (set != nullptr && sd != nullptr && pos >= 0.0 && voice.isActive())
            {
                const int slot = slotOf (*set, sd);
                vis->heads[k].store ((float) (pos / sd->length()), std::memory_order_relaxed);
                vis->headSlot[k].store (slot, std::memory_order_relaxed);
                vis->playPt[k].store (set->pointAt (slot, pos), std::memory_order_relaxed);
            }
            else
            {
                vis->heads[k].store (-1.0f, std::memory_order_relaxed);
                vis->playPt[k].store (-1, std::memory_order_relaxed);
            }
        }
    }

    for (int s = 0; s < NumSources; ++s)
        vis->sources[(size_t) s].store (src[s], std::memory_order_relaxed);

    const int nd = juce::jmin (matrix.numDestinations(), kMaxDests);
    for (int d = 0; d < nd; ++d)
        vis->modNorm[(size_t) d].store (matrix.getNormalised (d), std::memory_order_relaxed);

    vis->attractX.store (p (iAttractX), std::memory_order_relaxed);
    vis->attractY.store (p (iAttractY), std::memory_order_relaxed);
    vis->attract.store (p (iAttract), std::memory_order_relaxed);
    vis->beat.store (beatPos, std::memory_order_relaxed);
    int activeRoutes = 0, algo = 0;
    for (auto& rt : routes)
        if (rt.active) { ++activeRoutes; algo = rt.chain.currentAlgo(); }
    vis->fxAlgo.store (activeRoutes > 0 ? algo : (int) std::lround (p (iFxAlgo)), std::memory_order_relaxed);
    vis->activeRoutes.store (activeRoutes, std::memory_order_relaxed);
    vis->routeOverflow.store (routeOverflow ? 1 : 0, std::memory_order_relaxed);
    for (int s = 0; s < kNumSamples; ++s)
        vis->slotAudible[(size_t) s].store (slotAudible[(size_t) s] ? 1 : 0, std::memory_order_relaxed);
}
} // namespace bc
