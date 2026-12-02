#pragma once
// breakCloud parameter pool.
// Every value here is a host parameter. Ableton can automate it, MIDI-map it,
// and Max for Live modulators can map to it. The internal mod matrix can also
// target every float parameter (except the matrix amounts).

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace bc
{
constexpr int kNumPlayheads = 4;
constexpr int kNumMacros    = 8;
constexpr int kNumLfos      = 4;
constexpr int kNumSlots     = 16;
constexpr int kMaxPoints    = 1024;

//==============================================================================
// Modulation sources
enum Source
{
    SrcNone = 0,
    SrcLfo1, SrcLfo2, SrcLfo3, SrcLfo4,
    SrcMacro1, SrcMacro2, SrcMacro3, SrcMacro4, SrcMacro5, SrcMacro6, SrcMacro7, SrcMacro8,
    SrcVelocity, SrcNote, SrcModWheel, SrcAftertouch, SrcPitchBend,
    SrcCcA, SrcCcB, SrcCcC, SrcCcD,
    SrcRandom, SrcEnvFollow,
    SrcCloudEnergy, SrcCentroidX, SrcCentroidY, SrcCollisions,
    SrcProbe1X, SrcProbe1Y,
    NumSources
};

inline juce::StringArray sourceNames()
{
    return { "-",
             "LFO 1", "LFO 2", "LFO 3", "LFO 4",
             "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
             "Velocity", "Note", "Mod Wheel", "Aftertouch", "Pitch Bend",
             "CC 20", "CC 21", "CC 22", "CC 23",
             "Random", "Env Follow",
             "Cloud Energy", "Centroid X", "Centroid Y", "Collisions",
             "Probe 1 X", "Probe 1 Y" };
}

//==============================================================================
// IDs
inline juce::String phId (int i, const juce::String& p)   { return "ph" + juce::String (i + 1) + "_" + p; }
inline juce::String macroId (int i)                       { return "macro" + juce::String (i + 1); }
inline juce::String lfoId (int i, const juce::String& p)  { return "lfo" + juce::String (i + 1) + "_" + p; }
inline juce::String slotId (int i, const juce::String& p) { return "mod" + juce::String (i + 1) + "_" + p; }

//==============================================================================
// Float parameters (these are also the mod matrix destinations)
struct FloatSpec
{
    juce::String id, name;
    juce::NormalisableRange<float> range;
    float def;
    juce::String unit;
};

inline std::vector<FloatSpec> floatSpecs()
{
    std::vector<FloatSpec> s;
    auto add = [&s] (const juce::String& id, const juce::String& name, float lo, float hi, float def,
                     const juce::String& unit = {}, float centre = -1.0f)
    {
        juce::NormalisableRange<float> r (lo, hi);
        if (centre > lo && centre < hi)
            r.setSkewForCentre (centre);
        s.push_back ({ id, name, r, def, unit });
    };

    // Global
    add ("amen",  "Amen",  0.0f, 1.0f, 0.5f);           // how much the cloud may re-order the break
    add ("break", "Break", 0.0f, 1.0f, 0.2f);           // destruction: scales reverse / stutter / pitch jumps
    add ("gain",  "Gain", -36.0f, 6.0f, -6.0f, "dB");
    add ("bpm",   "Int BPM", 40.0f, 240.0f, 140.0f, "bpm"); // used only when the host gives no tempo

    // Physics
    add ("gravity",    "Gravity",   -1.0f, 1.0f, 0.0f);
    add ("spring",     "Spring",     0.0f, 20.0f, 4.0f, {}, 4.0f);
    add ("damping",    "Damping",    0.0f, 20.0f, 3.0f, {}, 3.0f);
    add ("attract",    "Attract",   -2.0f, 2.0f, 0.0f);
    add ("attractX",   "Attract X",  0.0f, 1.0f, 0.5f);
    add ("attractY",   "Attract Y",  0.0f, 1.0f, 0.5f);
    add ("turbulence", "Turbulence", 0.0f, 2.0f, 0.2f, {}, 0.5f);
    add ("kick",       "Kick",       0.0f, 2.0f, 0.5f);
    add ("spread",     "Spread",     0.0f, 2.0f, 1.0f);

    // Effects
    add ("stutter",    "Stutter",     0.0f, 1.0f, 0.15f);
    add ("tapestop",   "Tapestop",    0.0f, 1.0f, 0.0f);
    add ("tunnel",     "Tunnel",      0.0f, 1.0f, 0.0f);
    add ("tunnelFreq", "Tunnel Freq", 40.0f, 2000.0f, 220.0f, "Hz", 300.0f);
    add ("tunnelFb",   "Tunnel FB",   0.0f, 0.98f, 0.85f);

    // Playheads (probes)
    const float pans[kNumPlayheads] = { 0.0f, -0.4f, 0.4f, 0.0f };
    for (int i = 0; i < kNumPlayheads; ++i)
    {
        const juce::String n = "PH" + juce::String (i + 1) + " ";
        add (phId (i, "x"),         n + "Probe X",    0.0f, 1.0f, 0.2f + 0.2f * (float) i);
        add (phId (i, "y"),         n + "Probe Y",    0.0f, 1.0f, 0.5f);
        add (phId (i, "orbit"),     n + "Orbit",      0.0f, 0.5f, 0.15f);
        add (phId (i, "orbitRate"), n + "Orbit Rate", -4.0f, 4.0f, 0.2f, "Hz");
        add (phId (i, "catch"),     n + "Catch",      0.01f, 0.3f, 0.06f, {}, 0.08f);
        add (phId (i, "density"),   n + "Density",    0.0f, 1.0f, 0.8f);
        add (phId (i, "jump"),      n + "Jump",       0.0f, 1.0f, 0.5f);
        add (phId (i, "grain"),     n + "Grain",      10.0f, 1000.0f, 1000.0f, "ms", 200.0f);
        add (phId (i, "pitch"),     n + "Pitch",     -24.0f, 24.0f, 0.0f, "st");
        add (phId (i, "reverse"),   n + "Reverse",    0.0f, 1.0f, 0.1f);
        add (phId (i, "level"),     n + "Level",      0.0f, 1.0f, i == 0 ? 1.0f : 0.0f);
        add (phId (i, "pan"),       n + "Pan",       -1.0f, 1.0f, pans[i]);
    }

    for (int i = 0; i < kNumMacros; ++i)
        add (macroId (i), "Macro " + juce::String (i + 1), 0.0f, 1.0f, 0.0f);

    for (int i = 0; i < kNumLfos; ++i)
        add (lfoId (i, "rate"), "LFO " + juce::String (i + 1) + " Rate", 0.01f, 20.0f,
             0.5f / (float) (i + 1), "Hz", 1.0f);

    return s;
}

inline const juce::StringArray& destinationIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a;
        for (auto& f : floatSpecs())
            a.add (f.id);
        return a;
    }();
    return ids;
}

//==============================================================================
// Choice helpers
inline juce::StringArray lfoShapeNames()  { return { "Sine", "Triangle", "Saw", "Square", "S&H", "Smooth" }; }
inline juce::StringArray lfoSyncNames()   { return { "Free", "4 bar", "1 bar", "1/2", "1/4", "1/8", "1/16" }; }
inline double lfoSyncBeats (int i)        { static const double b[] = { 0, 16, 4, 2, 1, 0.5, 0.25 }; return b[juce::jlimit (0, 6, i)]; }
inline juce::StringArray quantizeNames()  { return { "1/4", "1/8", "1/16", "1/32" }; }
inline double quantizeBeats (int i)       { static const double b[] = { 1, 0.5, 0.25, 0.125 }; return b[juce::jlimit (0, 3, i)]; }
inline juce::StringArray runModeNames()   { return { "Free", "Transport", "Gate" }; }

//==============================================================================
inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto specs = floatSpecs();

    for (auto& f : specs)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { f.id, 1 }, f.name, f.range, f.def,
                                                           AudioParameterFloatAttributes().withLabel (f.unit)));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "quantize", 1 }, "Quantize", quantizeNames(), 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "runMode", 1 }, "Run Mode", runModeNames(), 0));
    layout.add (std::make_unique<AudioParameterInt>    (ParameterID { "beats", 1 }, "Beats", 1, 64, 16));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { "snap", 1 }, "Snap Onsets", true));

    for (int i = 0; i < kNumLfos; ++i)
    {
        const String n = "LFO " + String (i + 1);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "shape"), 1 }, n + " Shape", lfoShapeNames(), i % 6));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "sync"), 1 },  n + " Sync",  lfoSyncNames(), i == 0 ? 2 : 0));
    }

    // Mod matrix: 16 slots of source -> destination * amount
    StringArray destNames { "-" };
    for (auto& f : specs)
        destNames.add (f.name);

    auto destIndex = [&specs] (const char* id)
    {
        for (size_t i = 0; i < specs.size(); ++i)
            if (specs[i].id == id)
                return (int) i + 1;
        return 0;
    };

    struct Def { int src; const char* dst; float amt; };
    const Def defs[] = { { SrcLfo1,        "ph1_y",    0.25f },
                         { SrcModWheel,    "break",    0.6f  },
                         { SrcCloudEnergy, "tunnel",   0.3f  },
                         { SrcLfo2,        "attractX", 0.3f  } };
    constexpr int numDefs = (int) (sizeof (defs) / sizeof (defs[0]));

    for (int i = 0; i < kNumSlots; ++i)
    {
        const String n = "Mod " + String (i + 1);
        const bool hasDef = i < numDefs;
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { slotId (i, "src"), 1 }, n + " Src",
                                                            sourceNames(), hasDef ? defs[i].src : 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { slotId (i, "dst"), 1 }, n + " Dst",
                                                            destNames, hasDef ? destIndex (defs[i].dst) : 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { slotId (i, "amt"), 1 }, n + " Amount",
                                                           NormalisableRange<float> (-1.0f, 1.0f), hasDef ? defs[i].amt : 0.0f));
    }

    return layout;
}
} // namespace bc
