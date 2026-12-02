#pragma once
// breakCloud engine. Runs on the audio thread at control rate (32-sample chunks):
//   MIDI -> sources -> mod matrix -> physics -> probes/collisions -> grid ticks -> playheads -> tunnel

#include "Params.h"
#include "ModMatrix.h"
#include "Lfo.h"
#include "SampleData.h"
#include "Playhead.h"
#include "Tunnel.h"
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

class BreakEngine
{
public:
    void prepare (double sampleRate, int maxBlock, juce::AudioProcessorValueTreeState& apvts, VisualState& vis);
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, SampleData* sample, const HostTime& host);

private:
    static constexpr int kChunk = 32;

    struct PhIdx { int x, y, orbit, orbitRate, catchR, density, jump, grain, pitch, reverse, level, pan; };

    float p (int destIdx) const { return matrix.get (destIdx); }

    void handleMidi (const juce::MidiMessage& m, SampleData* sd);
    void computeSources (double dt);
    void stepPhysics (SampleData& sd, float dt);
    void updateProbes (SampleData& sd, float dt);
    void onTick (SampleData& sd, double tickBeat);
    void triggerPlayhead (int i, SampleData& sd, double target, bool allowFx);
    double syncRate (const SampleData& sd) const;
    void publish (SampleData* sd);

    double sr = 44100.0;
    VisualState* vis = nullptr;
    ModMatrix matrix;
    std::array<Lfo, kNumLfos> lfos;
    std::array<Playhead, kNumPlayheads> heads;
    Tunnel tunnel;
    juce::Random rng;

    // Cached destination indices
    std::array<PhIdx, kNumPlayheads> ph {};
    int iAmen = 0, iBreak = 0, iGain = 0, iBpm = 0;
    int iGravity = 0, iSpring = 0, iDamping = 0, iAttract = 0, iAttractX = 0, iAttractY = 0,
        iTurb = 0, iKick = 0, iSpread = 0;
    int iStutter = 0, iTape = 0, iTunnel = 0, iTunnelFreq = 0, iTunnelFb = 0;
    std::array<int, kNumMacros> iMacro {};
    std::array<int, kNumLfos> iLfoRate {};

    juce::AudioParameterChoice* quantize = nullptr;
    juce::AudioParameterChoice* runMode = nullptr;
    juce::AudioParameterInt* beats = nullptr;
    juce::AudioParameterBool* snap = nullptr;
    std::array<juce::AudioParameterChoice*, kNumLfos> lfoShape {}, lfoSync {};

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

    // Probes
    std::array<float, kNumPlayheads> probeX {}, probeY {}, probeR {}, orbitPhase {}, candAge {};
    std::array<int, kNumPlayheads> candidate {};

    // Physics and analysis sources
    double physTime = 0.0;
    float cloudEnergy = 0, centroidX = 0.5f, centroidY = 0.5f, collisionRate = 0;
    int collisionsThisStep = 0;
    float envFollow = 0, randomValue = 0;

    // Tapestop
    float tapeMul = 1.0f;
    bool tapeActive = false;

    juce::SmoothedValue<float> gainSmooth;
    SampleData* lastSample = nullptr;
};
} // namespace bc
