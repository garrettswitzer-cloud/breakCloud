#pragma once
// breakCloud engine. Runs on the audio thread at control rate (32-sample chunks):
//   MIDI -> sources -> mod matrix -> physics -> probes/collisions -> grid ticks -> playheads -> tunnel

#include "Params.h"
#include "ModMatrix.h"
#include "Lfo.h"
#include "SampleData.h"
#include "Playhead.h"
#include "Tunnel.h"
#include "Effects.h"
#include "VisualState.h"

namespace bc
{
struct HostTime
{
    bool hasBpm = false;
    double bpm = 120.0;
    bool playing = false;
    bool hasPpq = false;
    double ppq = 0.0;
};

using SlotBeats = std::array<std::atomic<int>, kNumSamples>;

class BreakEngine
{
public:
    /** Effect routes: each sample slot + effect switch combination gets its own FxChain,
        so a sample or playhead can skip single effects, and Post works after the effects. */
    static constexpr int kMaxRoutes = 10;

    void prepare (double sampleRate, int maxBlock, juce::AudioProcessorValueTreeState& apvts,
                  VisualState& vis, const SlotBeats& slotBeats, std::atomic<int>& auditionRequest);
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, SampleSet* set, const HostTime& host);

private:
    static constexpr int kChunk = 32;

    struct PhIdx { int x, y, orbit, orbitRate, catchR, density, jump, grain, pitch, reverse, level, pan, voices, spray, width, z, zWeight; };

    float p (int destIdx) const { return matrix.get (destIdx); }

    void handleMidi (const juce::MidiMessage& m, SampleSet* set);
    void computeSources (double dt, const SampleSet* set);
    float cloudSample (int shSource, int probe, const SampleSet* set) const;
    void stepPhysics (SampleSet& set, float dt);
    void updateProbes (SampleSet& set, float dt);
    void onTick (SampleSet& set, double tickBeat);
    void triggerPlayhead (int i, SampleSet& set, const SampleData* sd, double target, bool fromSequence, bool allowFx);
    const SampleData* sequenceSample (const SampleSet& set, int playhead) const;
    double syncRate (const SampleSet& set, const SampleData& sd) const;
    int slotOf (const SampleSet& set, const SampleData* sd) const;
    void publish (SampleSet* set);
    void updateSoloMute (const SampleSet* set, int len);
    void updateFxMasks();
    void updateSlotPlay (const SampleSet* set);
    double loopBeatsOf (int slot) const;
    int routeFor (int slot, int mask, int len);
    static float dbToGainOrSilent (float db) { return db <= -35.9f ? 0.0f : juce::Decibels::decibelsToGain (db); }
    int slotOfSample (const SampleSet* set, const SampleData* sd) const { return set != nullptr ? slotOf (*set, sd) : 0; }
    FxChain::Settings fxSettings() const;

    double sr = 44100.0;
    VisualState* vis = nullptr;
    const SlotBeats* slotBeats = nullptr;
    ModMatrix matrix;
    std::array<Lfo, kNumLfos> lfos;
    std::array<Playhead, kNumPlayheads> heads;
    struct Route
    {
        bool active = false, used = false;
        int slot = -1, mask = 0x1F;
        float silentSec = 0.0f, postGain = 1.0f;
        FxChain chain;
        float L[kChunk] {}, R[kChunk] {};
    };
    std::array<Route, kMaxRoutes> routes;
    std::array<int, kNumSamples> sampleMask {};
    std::array<int, kNumPlayheads> headMask {};
    std::array<juce::AudioParameterBool*, kNumSamples * kNumFxBlocks> smpFx {};
    std::array<juce::AudioParameterBool*, kNumPlayheads * kNumFxBlocks> phFx {};
    std::array<int, kNumSamples> iPre {}, iPost {};
    // v0.7 trim and pitch, per slot. Updated each chunk (they can be modulated).
    std::array<int, kNumSamples> iStart {}, iEnd {}, iPitch {};
    std::array<juce::AudioParameterChoice*, kNumSamples> smpPitchMode {};
    std::array<double, kNumSamples> trimLo {}, trimHi {};      // 0..1 of the file
    std::array<double, kNumSamples> trimLoS {}, trimHiS {};    // in samples (of the loaded file)
    std::array<double, kNumSamples> pitchF {};                  // playback rate factor, 2^(st/12)
    std::array<bool, kNumSamples> varispeed {};
    std::array<float, kNumSamples> preGain {};
    SlotGains auditionGains {};
    bool routeOverflow = false;
    bool firstGainUpdate = true;   // the first chunk after prepare starts at the target gains (no fade from 1)
    Voice audition;
    std::atomic<int>* auditionRequest = nullptr;
    juce::Random rng;

    // Cached destination indices
    std::array<PhIdx, kNumPlayheads> ph {};
    int iAmen = 0, iBreak = 0, iGain = 0, iBpm = 0;
    int iGravity = 0, iSpring = 0, iDamping = 0, iAttract = 0, iAttractX = 0, iAttractY = 0,
        iTurb = 0, iKick = 0, iSpread = 0;
    int iStutter = 0, iTape = 0, iTunnel = 0, iTunnelFreq = 0, iTunnelFb = 0;
    std::array<int, kNumMacros> iMacro {};
    std::array<int, kNumLfos> iLfoRate {};
    int iWarpPitch = 0, iWarpPan = 0, iWarpLevel = 0;
    int iFilterCutoff = 0, iFilterRes = 0, iDrive = 0, iDriveTone = 0, iCrushBits = 0, iCrushRate = 0;
    int iDelayMix = 0, iDelayFb = 0, iDelayTone = 0, iDelayWidth = 0;
    int iReverbMix = 0, iReverbSize = 0, iReverbDamp = 0, iReverbWidth = 0;
    int iFxAlgo = 0, iFilterDrive = 0, iFilterMix = 0, iFilterSpread = 0, iDriveBias = 0, iDriveMix = 0, iDriveOut = 0, iCrushMix = 0;
    int iTunnelDamp = 0, iTunnelSpread = 0, iTapeLength = 0, iDelayLowCut = 0, iDelayWobble = 0, iDelayDuck = 0;
    int iReverbPredelay = 0, iReverbLowCut = 0, iReverbFreeze = 0;
    juce::AudioParameterChoice* driveType = nullptr;
    std::array<juce::AudioParameterBool*, kNumPlayheads> phMute {}, phSolo {};
    std::array<juce::AudioParameterBool*, kNumSamples> smpMute {}, smpSolo {};
    std::array<bool, kNumSamples> slotAudible {};
    std::array<bool, kNumPlayheads> headAudible {};
    std::array<float, kNumSamples> slotGain {};
    std::array<float, kNumPlayheads> headGain {};
    std::array<SlotGains, kNumPlayheads> chunkGains {};
    double tapeStartInBar = 99.0;
    juce::AudioParameterChoice* filterType = nullptr;
    juce::AudioParameterChoice* delayTime = nullptr;
    std::array<juce::AudioParameterChoice*, kNumLfos> lfoShSrc {}, lfoShProbe {};

    juce::AudioParameterChoice* quantize = nullptr;
    juce::AudioParameterChoice* runMode = nullptr;
    juce::AudioParameterChoice* noteMode = nullptr;
    juce::AudioParameterBool* snap = nullptr;
    std::array<juce::AudioParameterChoice*, kNumLfos> lfoShape {}, lfoSync {};
    std::array<juce::AudioParameterChoice*, kNumPlayheads> phSource {};

    float src[NumSources] {};

    // MIDI state
    float velocity = 0, noteNorm = 0, modWheel = 0, aftertouch = 0, pitchBend = 0.5f;
    float cc[4] {};
    int heldNotes = 0;
    int noteToHead[128];
    int rrHead = 0;
    std::array<bool, kNumPlayheads> locked {};

    // Clock
    double beatPos = 0.0;
    double bpmNow = 120.0;
    long long lastTick = LLONG_MIN;
    bool wasRunning = false;

    // Probes: the nearest points inside the catch radius, nearest first
    std::array<float, kNumPlayheads> probeX {}, probeY {}, probeZ {}, probeR {}, orbitPhase {}, candAge {};
    std::array<std::array<int, kMaxVoices>, kNumPlayheads> cands {};
    std::array<int, kNumPlayheads> candCount {};

    // Physics and analysis sources
    double physTime = 0.0;
    float cloudEnergy = 0, centroidX = 0.5f, centroidY = 0.5f, collisionRate = 0;
    int collisionsThisStep = 0;
    float envFollow = 0, randomValue = 0;

    // Tapestop
    float tapeMul = 1.0f;
    bool tapeActive = false;

    juce::SmoothedValue<float> gainSmooth;
    SampleSet* lastSet = nullptr;
};
} // namespace bc
