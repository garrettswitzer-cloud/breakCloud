#include "BreakEngine.h"

namespace bc
{
void BreakEngine::prepare (double sampleRate, int, juce::AudioProcessorValueTreeState& apvts, VisualState& v)
{
    sr = sampleRate;
    vis = &v;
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
        ph[(size_t) i] = { idx (phId (i, "x")), idx (phId (i, "y")), idx (phId (i, "orbit")), idx (phId (i, "orbitRate")),
                           idx (phId (i, "catch")), idx (phId (i, "density")), idx (phId (i, "jump")), idx (phId (i, "grain")),
                           idx (phId (i, "pitch")), idx (phId (i, "reverse")), idx (phId (i, "level")), idx (phId (i, "pan")) };
    for (int i = 0; i < kNumMacros; ++i) iMacro[(size_t) i] = idx (macroId (i));
    for (int i = 0; i < kNumLfos; ++i)
    {
        iLfoRate[(size_t) i] = idx (lfoId (i, "rate"));
        lfoShape[(size_t) i] = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "shape")));
        lfoSync[(size_t) i]  = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (lfoId (i, "sync")));
    }

    quantize = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("quantize"));
    runMode  = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("runMode"));
    beats    = dynamic_cast<juce::AudioParameterInt*>    (apvts.getParameter ("beats"));
    snap     = dynamic_cast<juce::AudioParameterBool*>   (apvts.getParameter ("snap"));

    for (auto& h : heads) h.prepare (sr);
    tunnel.prepare (sr);
    std::fill (std::begin (noteToHead), std::end (noteToHead), -1);
    candidate.fill (-1);
    locked.fill (false);
    gainSmooth.reset (sr, 0.02);
    gainSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p (iGain)));
    lastTick = LLONG_MIN;
    wasRunning = false;
}

//==============================================================================
double BreakEngine::syncRate (const SampleData& sd) const
{
    // Source samples per output sample so that `beats` beats of the sample last `beats` beats at bpmNow
    const double loopSeconds = (double) beats->get() * 60.0 / juce::jmax (1.0, bpmNow);
    return (double) sd.length() / (loopSeconds * sr);
}

//==============================================================================
void BreakEngine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, SampleData* sd, const HostTime& host)
{
    out.clear();
    const int n = out.getNumSamples();
    float* L = out.getWritePointer (0);
    float* R = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;

    // Temporary right channel for mono outputs
    float monoR[kChunk];

    if (sd != lastSample)
    {
        for (auto& h : heads) h.stop();
        candidate.fill (-1);
        lastSample = sd;
    }

    const int mode = runMode->getIndex();
    if (mode == 1 && host.playing && host.hasPpq)
        beatPos = host.ppq;

    auto midiIt = midi.begin();

    for (int start = 0; start < n; start += kChunk)
    {
        const int len = juce::jmin (kChunk, n - start);
        const double dt = len / sr;

        for (; midiIt != midi.end() && (*midiIt).samplePosition < start + len; ++midiIt)
            handleMidi ((*midiIt).getMessage(), sd);

        computeSources (dt);
        matrix.compute (src);
        bpmNow = host.hasBpm ? host.bpm : (double) p (iBpm);

        const bool running = mode == 0 ? true : (mode == 1 ? host.playing : heldNotes > 0);
        const bool hasSample = sd != nullptr && sd->length() > 1024 && ! sd->points.empty();

        if (hasSample)
        {
            stepPhysics (*sd, (float) dt);
            updateProbes (*sd, (float) dt);

            if (running)
            {
                const double div = quantizeBeats (quantize->getIndex());
                const auto tick = (long long) std::floor (beatPos / div + 1.0e-9);
                if (! wasRunning || tick != lastTick)
                {
                    lastTick = tick;
                    onTick (*sd, (double) tick * div);
                }
                beatPos += dt * bpmNow / 60.0;
            }
            else if (wasRunning)
            {
                for (auto& h : heads) h.stop();
                tapeActive = false;
                tapeMul = 1.0f;
            }
        }
        wasRunning = running && hasSample;

        // Tapestop: slow down over one beat
        if (tapeActive)
            tapeMul = juce::jmax (0.0f, tapeMul - (float) (dt * bpmNow / 60.0));

        // Render
        float* l = L + start;
        float* r = R != nullptr ? R + start : monoR;
        if (R == nullptr) std::fill (monoR, monoR + len, 0.0f);

        if (hasSample)
        {
            for (int i = 0; i < kNumPlayheads; ++i)
            {
                const float level = p (ph[(size_t) i].level);
                if (level < 0.001f && ! heads[(size_t) i].isActive()) continue;
                const float pan = p (ph[(size_t) i].pan);
                const float a = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                heads[(size_t) i].render (*sd, l, r, len, level * std::cos (a), level * std::sin (a), tapeMul);
            }
        }

        tunnel.process (l, r, len, p (iTunnel), p (iTunnelFreq), p (iTunnelFb));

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

    publish (sd);
}

//==============================================================================
void BreakEngine::handleMidi (const juce::MidiMessage& m, SampleData* sd)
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

        // Notes from C1 (36) up play slices directly. The playhead stays on that slice while the key is held.
        if (sd != nullptr && sd->length() > 1024 && m.getNoteNumber() >= 36 && ! sd->onsets.empty())
        {
            const int slice = (m.getNoteNumber() - 36) % (int) sd->onsets.size();
            int h = -1;
            for (int k = 0; k < kNumPlayheads; ++k)
            {
                const int c = (rrHead + k) % kNumPlayheads;
                if (p (ph[(size_t) c].level) > 0.001f && ! locked[(size_t) c]) { h = c; break; }
            }
            if (h < 0) h = 0;
            rrHead = (h + 1) % kNumPlayheads;

            triggerPlayhead (h, *sd, (double) sd->onsets[(size_t) slice], false);
            locked[(size_t) h] = true;
            noteToHead[m.getNoteNumber()] = h;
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
void BreakEngine::computeSources (double dt)
{
    for (int l = 0; l < kNumLfos; ++l)
    {
        const int sync = lfoSync[(size_t) l]->getIndex();
        if (sync > 0)
            lfos[(size_t) l].setPhase (beatPos / lfoSyncBeats (sync));
        else
            lfos[(size_t) l].advance (dt, p (iLfoRate[(size_t) l]));
        src[SrcLfo1 + l] = lfos[(size_t) l].value (lfoShape[(size_t) l]->getIndex());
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
void BreakEngine::stepPhysics (SampleData& sd, float dt)
{
    const float g = p (iGravity), k = p (iSpring), att = p (iAttract);
    const float ax = p (iAttractX), ay = p (iAttractY), turb = p (iTurb), spread = p (iSpread);
    const float dampMul = std::exp (-p (iDamping) * dt);
    const float glowMul = std::exp (-4.0f * dt);
    physTime += dt;
    const auto t = (float) std::fmod (physTime, 1000.0);

    float sumV = 0, sx = 0, sy = 0;
    for (auto& pt : sd.points)
    {
        const float hx = 0.5f + (pt.hx - 0.5f) * spread;
        const float hy = 0.5f + (pt.hy - 0.5f) * spread;

        float fx = k * (hx - pt.x);
        float fy = k * (hy - pt.y) - 2.0f * g;
        float fz = k * (pt.hz - pt.z);

        if (std::abs (att) > 1.0e-6f)
        {
            const float dx = ax - pt.x, dy = ay - pt.y;
            const float inv = att * 0.2f / (dx * dx + dy * dy + 0.01f);
            fx += dx * inv;
            fy += dy * inv;
        }
        if (turb > 0.0f)
        {
            fx += turb * std::sin (pt.y * 9.0f + t * 1.3f + pt.z * 4.0f);
            fy += turb * std::cos (pt.x * 7.0f - t * 0.9f);
            fz += turb * 0.5f * std::sin ((pt.x + pt.y) * 5.0f + t);
        }

        pt.vx = (pt.vx + fx * dt) * dampMul;
        pt.vy = (pt.vy + fy * dt) * dampMul;
        pt.vz = (pt.vz + fz * dt) * dampMul;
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

    const auto np = (float) sd.points.size();
    cloudEnergy = juce::jlimit (0.0f, 1.0f, std::sqrt (sumV / np) * 2.0f);
    centroidX = sx / np;
    centroidY = sy / np;
}

//==============================================================================
void BreakEngine::updateProbes (SampleData& sd, float dt)
{
    collisionsThisStep = 0;
    const float kick = p (iKick);

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        const auto& ix = ph[(size_t) i];
        if (p (ix.level) < 0.001f) { candidate[(size_t) i] = -1; continue; }

        orbitPhase[(size_t) i] += juce::MathConstants<float>::twoPi * p (ix.orbitRate) * dt;
        orbitPhase[(size_t) i] = std::fmod (orbitPhase[(size_t) i], juce::MathConstants<float>::twoPi);
        const float r = p (ix.orbit);
        probeX[(size_t) i] = juce::jlimit (0.0f, 1.0f, p (ix.x) + r * std::cos (orbitPhase[(size_t) i]));
        probeY[(size_t) i] = juce::jlimit (0.0f, 1.0f, p (ix.y) + r * std::sin (orbitPhase[(size_t) i]));
        probeR[(size_t) i] = p (ix.catchR);

        const float px = probeX[(size_t) i], py = probeY[(size_t) i];
        int best = -1;
        float bestD = probeR[(size_t) i] * probeR[(size_t) i];
        for (int j = 0; j < (int) sd.points.size(); ++j)
        {
            const auto& pt = sd.points[(size_t) j];
            const float dx = pt.x - px, dy = pt.y - py;
            const float d2 = dx * dx + dy * dy;
            if (d2 < bestD) { bestD = d2; best = j; }
        }

        if (best >= 0)
        {
            auto& pt = sd.points[(size_t) best];
            if (best != candidate[(size_t) i] && pt.glow < 0.25f)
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
            candidate[(size_t) i] = best;
            candAge[(size_t) i] = 0.0f;
        }
        else
        {
            candAge[(size_t) i] += dt;
            if (candAge[(size_t) i] > 0.5f) candidate[(size_t) i] = -1;
        }
    }

    const float inst = (float) collisionsThisStep / juce::jmax (1.0e-6f, dt);
    collisionRate += (inst - collisionRate) * (1.0f - std::exp (-dt / 0.3f));
}

//==============================================================================
void BreakEngine::onTick (SampleData& sd, double tickBeat)
{
    randomValue = rng.nextFloat();

    const float amen = p (iAmen), brk = p (iBreak);
    const double div = quantizeBeats (quantize->getIndex());

    // Tapestop: may start on the last beat of a bar, always ends at the bar start
    const double inBar = tickBeat - 4.0 * std::floor (tickBeat / 4.0);
    if (inBar < div * 0.5)
    {
        tapeActive = false;
        tapeMul = 1.0f;
    }
    else if (std::abs (inBar - 3.0) < div * 0.5 && rng.nextFloat() < p (iTape) * (0.5f + 0.5f * brk))
    {
        tapeActive = true;
    }
    if (tapeActive) return;

    const double loopBeats = (double) beats->get();
    double inLoop = std::fmod (tickBeat, loopBeats);
    if (inLoop < 0) inLoop += loopBeats;
    const double seqPos = inLoop / loopBeats * sd.length();

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        if (locked[(size_t) i]) continue;
        const auto& ix = ph[(size_t) i];
        if (p (ix.level) < 0.001f) continue;
        if (rng.nextFloat() > p (ix.density)) continue; // keep playing what it plays

        double target = seqPos;
        const float jumpProb = juce::jlimit (0.0f, 1.0f, p (ix.jump) * amen * 2.0f);
        const int c = candidate[(size_t) i];
        if (c >= 0 && rng.nextFloat() < jumpProb)
        {
            const auto& pt = sd.points[(size_t) c];
            target = snap->get() ? (double) sd.onsets[(size_t) pt.slice] : (double) pt.start;
        }
        triggerPlayhead (i, sd, target, true);
    }
}

//==============================================================================
void BreakEngine::triggerPlayhead (int i, SampleData& sd, double target, bool allowFx)
{
    const auto& ix = ph[(size_t) i];
    const float brk = p (iBreak);
    const double div = quantizeBeats (quantize->getIndex());

    float semis = p (ix.pitch);
    bool reverse = false;
    double loopLen = 0.0;
    double rate = syncRate (sd);
    const double tickSrc = div * 60.0 / juce::jmax (1.0, bpmNow) * sr * rate; // source samples in one tick at 1x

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
    double pos = target;
    if (reverse)
    {
        pos = target + tickSrc;   // play the same segment backwards
        rate = -rate;
    }
    pos = std::fmod (pos, (double) sd.length());

    const float grainMs = p (ix.grain);
    const int gate = grainMs >= 995.0f ? INT_MAX : juce::jmax (64, (int) (grainMs * 0.001f * sr));

    heads[(size_t) i].trigger (pos, rate, gate, loopLen);
}

//==============================================================================
void BreakEngine::publish (SampleData* sd)
{
    if (vis == nullptr) return;

    if (sd != nullptr)
    {
        const int np = juce::jmin ((int) sd->points.size(), kMaxPoints);
        for (int j = 0; j < np; ++j)
        {
            const auto& pt = sd->points[(size_t) j];
            vis->pts[(size_t) j * 4 + 0].store (pt.x, std::memory_order_relaxed);
            vis->pts[(size_t) j * 4 + 1].store (pt.y, std::memory_order_relaxed);
            vis->pts[(size_t) j * 4 + 2].store (pt.z, std::memory_order_relaxed);
            vis->pts[(size_t) j * 4 + 3].store (pt.glow, std::memory_order_relaxed);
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
        vis->probes[base + 4].store ((float) candidate[(size_t) i], std::memory_order_relaxed);

        const double pos = heads[(size_t) i].position();
        const float norm = (sd != nullptr && pos >= 0.0 && sd->length() > 0) ? (float) (pos / sd->length()) : -1.0f;
        vis->heads[(size_t) i].store (heads[(size_t) i].isActive() ? norm : -1.0f, std::memory_order_relaxed);
    }

    for (int s = 0; s < NumSources; ++s)
        vis->sources[(size_t) s].store (src[s], std::memory_order_relaxed);

    vis->attractX.store (p (iAttractX), std::memory_order_relaxed);
    vis->attractY.store (p (iAttractY), std::memory_order_relaxed);
    vis->attract.store (p (iAttract), std::memory_order_relaxed);
}
} // namespace bc
