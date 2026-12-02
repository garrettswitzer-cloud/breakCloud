#pragma once
// breakCloud parameter pool.
// Every value here is a host parameter. Ableton can automate it, MIDI-map it,
// and Max for Live modulators can map to it. The internal mod matrix can also
// target every float parameter (except the matrix amounts).
//
// Each parameter has a UI group and a help text. The editor's info bar shows the help.
//
// IMPORTANT: add new float parameters at the END of floatSpecs(). The matrix stores
// destinations by index, so inserting in the middle changes old sessions.

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <map>

namespace bc
{
constexpr int kNumPlayheads = 4;
constexpr int kNumMacros    = 8;
constexpr int kNumLfos      = 4;
constexpr int kNumSlots     = 16;   // mod matrix slots
constexpr int kNumSamples   = 8;    // sample pool slots
constexpr int kMaxVoices    = 8;    // grain voices per playhead
constexpr int kMaxPoints    = 1024; // points per analysed sample
constexpr int kMaxCloud     = 2048; // points in the combined cloud
constexpr int kMaxDests     = 160;
constexpr int kNumFxAlgos   = 8;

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

inline bool isBipolarSource (int s) { return s >= SrcLfo1 && s <= SrcLfo4; }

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

inline juce::String sourceHelp (int s)
{
    static const char* h[] = {
        "No source. This slot does nothing.",
        "LFO 1. Bipolar (-1 to +1). Set rate, shape and sync in the LFO 1 section.",
        "LFO 2. Bipolar (-1 to +1).", "LFO 3. Bipolar (-1 to +1).", "LFO 4. Bipolar (-1 to +1).",
        "Macro 1 (0 to 1). Map it in Ableton to control many destinations with one control.",
        "Macro 2 (0 to 1).", "Macro 3 (0 to 1).", "Macro 4 (0 to 1).", "Macro 5 (0 to 1).",
        "Macro 6 (0 to 1).", "Macro 7 (0 to 1).", "Macro 8 (0 to 1).",
        "Velocity of the last MIDI note (0 to 1).",
        "Note number of the last MIDI note (0 to 1 over the full MIDI range).",
        "MIDI CC 1, the mod wheel (0 to 1).",
        "Channel pressure or poly aftertouch (0 to 1).",
        "Pitch bend (0 to 1, centre is 0.5).",
        "MIDI CC 20 (0 to 1).", "MIDI CC 21 (0 to 1).", "MIDI CC 22 (0 to 1).", "MIDI CC 23 (0 to 1).",
        "A new random value (0 to 1) on each grid tick.",
        "The output level of breakCloud (0 to 1). Use it for feedback effects.",
        "How fast the cloud points move (0 to 1). Kicks and turbulence increase it.",
        "Centre of mass of the cloud, left to right (0 to 1).",
        "Centre of mass of the cloud, bottom to top (0 to 1).",
        "How many points the probes catch per second (60 per second = 1).",
        "Live X position of probe 1, including its orbit (0 to 1).",
        "Live Y position of probe 1, including its orbit (0 to 1)." };
    return (s >= 0 && s < NumSources) ? juce::String (h[s]) : juce::String();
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
    juce::String group;   // UI section
    juce::String help;    // info bar text
};

inline std::vector<FloatSpec> floatSpecs()
{
    std::vector<FloatSpec> s;
    juce::String group;
    auto add = [&s, &group] (const juce::String& id, const juce::String& name, float lo, float hi, float def,
                             const juce::String& unit, float centre, const juce::String& help, float step = 0.0f)
    {
        juce::NormalisableRange<float> r (lo, hi, step);
        if (centre > lo && centre < hi)
            r.setSkewForCentre (centre);
        s.push_back ({ id, name, r, def, unit, group, help });
    };

    group = "global";
    add ("amen",  "Amen",  0.0f, 1.0f, 0.75f, {}, -1,
         "How often the playheads jump to the point their probe caught. 0 = play the break in order. 1 = jump on most ticks.");
    add ("break", "Break", 0.0f, 1.0f, 0.2f, {}, -1,
         "Destruction. Adds octave jumps and makes Reverse and Stutter more likely.");
    add ("gain",  "Gain", -36.0f, 6.0f, -6.0f, "dB", -1, "Output level.");
    add ("bpm",   "Int BPM", 40.0f, 240.0f, 140.0f, "bpm", -1,
         "Tempo when the host gives no tempo (for example, in the standalone app).");

    group = "physics";
    add ("gravity", "Gravity", -1.0f, 1.0f, 0.0f, {}, -1,
         "Pushes all points down (dark) or up (bright). The probes then catch different sounds.");
    add ("spring", "Spring", 0.0f, 20.0f, 4.0f, {}, 4.0f,
         "Pulls each point back to its home position. High = the cloud stays tidy. Low = changes last longer.");
    add ("damping", "Damping", 0.0f, 20.0f, 3.0f, {}, 3.0f,
         "Removes motion. High = points stop quickly. Low = points bounce and swing.");
    add ("attract", "Attract", -2.0f, 2.0f, 0.0f, {}, -1,
         "Attractor strength. Positive pulls points to the ring in the cloud. Negative pushes them away.");
    add ("attractX", "Attract X", 0.0f, 1.0f, 0.5f, {}, -1, "Attractor position, left to right (time).");
    add ("attractY", "Attract Y", 0.0f, 1.0f, 0.5f, {}, -1, "Attractor position, bottom to top (brightness).");
    add ("turbulence", "Turbulence", 0.0f, 2.0f, 0.2f, {}, 0.5f,
         "A moving flow field that stirs the cloud. More turbulence = more change in the pattern.");
    add ("kick", "Kick", 0.0f, 2.0f, 0.5f, {}, -1,
         "How hard a probe pushes a point when it catches it. Kicked points fly away and come back on the spring.");
    add ("spread", "Spread", 0.0f, 2.0f, 1.0f, {}, -1,
         "Scales the cloud around its centre. Below 1 = squeeze points together. Above 1 = spread them out.");

    group = "fx";
    add ("stutter", "Stutter", 0.0f, 1.0f, 0.15f, {}, -1,
         "Chance that a retrigger loops a short part of the slice (1/2, 1/3, 1/4 or 1/8 of a tick). Break makes it more likely.");
    add ("tapestop", "Tapestop", 0.0f, 1.0f, 0.0f, {}, -1,
         "Chance of a tape stop on beat 4 of a bar. Playback slows to zero over one beat and starts again on the next bar.");
    add ("tunnel", "Tunnel", 0.0f, 1.0f, 0.0f, {}, -1,
         "Mix of a tuned resonant comb. Gives a hollow, pitched tone.");
    add ("tunnelFreq", "Tunnel Freq", 40.0f, 2000.0f, 220.0f, "Hz", 300.0f, "Pitch of the tunnel resonance.");
    add ("tunnelFb", "Tunnel FB", 0.0f, 0.98f, 0.85f, {}, -1, "Tunnel feedback. High = long, ringing tone.");

    const float pans[kNumPlayheads] = { 0.0f, -0.4f, 0.4f, 0.0f };
    for (int i = 0; i < kNumPlayheads; ++i)
    {
        group = "ph" + juce::String (i + 1);
        const juce::String n = "PH" + juce::String (i + 1) + " ";
        add (phId (i, "x"), n + "Probe X", 0.0f, 1.0f, 0.2f + 0.2f * (float) i, {}, -1,
             "Centre of the probe orbit, left to right. Left = start of the sample, right = end.");
        add (phId (i, "y"), n + "Probe Y", 0.0f, 1.0f, 0.5f, {}, -1,
             "Centre of the probe orbit, bottom to top. Bottom = dark sounds (kicks), top = bright sounds (hats).");
        add (phId (i, "orbit"), n + "Orbit", 0.0f, 0.5f, 0.15f, {}, -1, "Radius of the probe's circular path.");
        add (phId (i, "orbitRate"), n + "Orbit Rate", -4.0f, 4.0f, 0.2f, "Hz", -1,
             "Speed of the probe on its orbit. Negative = the other direction.");
        add (phId (i, "catch"), n + "Catch", 0.01f, 0.3f, 0.06f, {}, 0.08f,
             "Radius of the probe. Larger = it catches points more often and from further away.");
        add (phId (i, "density"), n + "Density", 0.0f, 1.0f, 0.8f, {}, -1,
             "Chance that this playhead retriggers on a tick. If it does not, it keeps playing.");
        add (phId (i, "jump"), n + "Jump", 0.0f, 1.0f, 0.75f, {}, -1,
             "Chance to jump to the caught point instead of the next part of the break. Amen scales this.");
        add (phId (i, "grain"), n + "Grain", 10.0f, 1000.0f, 1000.0f, "ms", 200.0f,
             "Length of each grain. Max = no gate. Short = clicks and granular textures.");
        add (phId (i, "pitch"), n + "Pitch", -24.0f, 24.0f, 0.0f, "st", -1, "Transpose in semitones. This also changes speed.");
        add (phId (i, "reverse"), n + "Reverse", 0.0f, 1.0f, 0.1f, {}, -1,
             "Chance to play a retriggered slice backwards. Break makes it more likely.");
        add (phId (i, "level"), n + "Level", 0.0f, 1.0f, i == 0 ? 1.0f : 0.0f, {}, -1,
             "Volume of this playhead. At 0 the playhead and its probe are off.");
        add (phId (i, "pan"), n + "Pan", -1.0f, 1.0f, pans[i], {}, -1, "Stereo position.");
    }

    group = "macros";
    for (int i = 0; i < kNumMacros; ++i)
        add (macroId (i), "Macro " + juce::String (i + 1), 0.0f, 1.0f, 0.0f, {}, -1,
             "A free control. Use it as a matrix source, and map it in Ableton or from MIDI.");

    for (int i = 0; i < kNumLfos; ++i)
    {
        group = "lfo" + juce::String (i + 1);
        add (lfoId (i, "rate"), "LFO " + juce::String (i + 1) + " Rate", 0.01f, 20.0f, 0.5f / (float) (i + 1), "Hz", 1.0f,
             "LFO speed when Sync is Free.");
    }

    // ---- Added in v0.2 (keep at the end) ----
    for (int i = 0; i < kNumPlayheads; ++i)
    {
        group = "ph" + juce::String (i + 1);
        const juce::String n = "PH" + juce::String (i + 1) + " ";
        add (phId (i, "voices"), n + "Voices", 1.0f, (float) kMaxVoices, 1.0f, {}, -1,
             "Grains that play at the same time. Extra voices play the other points the probe holds, so one tick layers several sounds.",
             1.0f);
        add (phId (i, "spray"), n + "Spray", 0.0f, 1.0f, 0.0f, {}, -1,
             "Random offset of each grain start, up to two ticks. Smears and doubles the hits.");
        add (phId (i, "width"), n + "Width", 0.0f, 1.0f, 0.5f, {}, -1,
             "Stereo spread of the voices around Pan.");
    }

    // ---- Added in v0.3 (keep at the end) ----
    group = "warp";
    add ("warpPitch", "Warp Pitch", -1.0f, 1.0f, 0.5f, {}, -1,
         "How much a point's vertical displacement bends its pitch. A point pushed up 0.25 plays about 6 semitones higher at 0.5. "
         "This makes physics audible: kicked and pulled points sound different.");
    add ("warpPan", "Warp Pan", -1.0f, 1.0f, 0.5f, {}, -1,
         "How much a point's sideways displacement moves it in stereo.");
    add ("warpLevel", "Warp Level", 0.0f, 1.0f, 0.3f, {}, -1,
         "How much a point's depth displacement changes its volume. Points pushed to the front play louder.");

    group = "filter";
    add ("filterCutoff", "Filter Cutoff", 20.0f, 20000.0f, 20000.0f, "Hz", 1000.0f, "Filter frequency. Set the filter type to use it.");
    add ("filterRes", "Filter Res", 0.0f, 1.0f, 0.15f, {}, -1, "Filter resonance. High = a sharp peak at the cutoff.");

    group = "drive";
    add ("drive", "Drive", 0.0f, 1.0f, 0.0f, {}, -1, "Overdrive. Soft saturation that gets harder as you turn it up.");
    add ("driveTone", "Drive Tone", 0.0f, 1.0f, 0.6f, {}, -1, "Brightness after the drive. Low = darker.");
    add ("crushBits", "Crush Bits", 2.0f, 16.0f, 16.0f, "bit", -1, "Bit depth. 16 = clean. Low = gritty, stepped sound.");
    add ("crushRate", "Crush Rate", 0.0f, 1.0f, 0.0f, {}, -1, "Sample-rate reduction. 0 = off. High = aliased, lo-fi sound.");

    group = "delay";
    add ("delayMix", "Delay Mix", 0.0f, 1.0f, 0.0f, {}, -1, "Level of the tempo-synced delay.");
    add ("delayFb", "Delay FB", 0.0f, 0.95f, 0.4f, {}, -1, "Delay feedback. High = many repeats.");
    add ("delayTone", "Delay Tone", 0.0f, 1.0f, 0.6f, {}, -1, "Brightness of the repeats. Low = each repeat gets darker.");
    add ("delayWidth", "Delay Width", 0.0f, 1.0f, 0.7f, {}, -1, "Ping-pong amount. 0 = mono repeats, 1 = repeats bounce left and right.");

    group = "reverb";
    add ("reverbMix", "Reverb Mix", 0.0f, 1.0f, 0.0f, {}, -1, "Level of the reverb.");
    add ("reverbSize", "Reverb Size", 0.0f, 1.0f, 0.6f, {}, -1, "Room size. High = long tail.");
    add ("reverbDamp", "Reverb Damp", 0.0f, 1.0f, 0.5f, {}, -1, "High-frequency damping. High = darker tail.");
    add ("reverbWidth", "Reverb Width", 0.0f, 1.0f, 1.0f, {}, -1, "Stereo width of the reverb.");

    // ---- Added in v0.4 (keep at the end) ----
    group = "chain";
    add ("fxAlgo", "FX Algo", 0.0f, (float) (kNumFxAlgos - 1), 0.0f, {}, -1,
         "Effect order (algorithm). Each value is a different routing of Filter, Drive, Tunnel, Delay and Reverb, "
         "in series or in parallel. You can modulate it: the chain switches with a short fade.", 1.0f);

    group = "filter";
    add ("filterDrive", "Filter Drive", 0.0f, 1.0f, 0.0f, {}, -1, "Saturation before the filter. Adds grit to resonant sweeps.");
    add ("filterMix", "Filter Mix", 0.0f, 1.0f, 1.0f, {}, -1, "Blend of filtered and dry signal.");
    add ("filterSpread", "Filter Spread", -1.0f, 1.0f, 0.0f, "oct", -1, "Stereo cutoff offset. Left goes down and right goes up (or the reverse), up to one octave.");

    group = "drive";
    add ("driveBias", "Drive Bias", -1.0f, 1.0f, 0.0f, {}, -1, "Asymmetry. Adds even harmonics, like a tube.");
    add ("driveMix", "Drive Mix", 0.0f, 1.0f, 1.0f, {}, -1, "Blend of driven and dry signal (parallel drive).");
    add ("driveOut", "Drive Out", -18.0f, 6.0f, 0.0f, "dB", -1, "Level after the drive.");
    add ("crushMix", "Crush Mix", 0.0f, 1.0f, 1.0f, {}, -1, "Blend of crushed and clean signal.");

    group = "fx";
    add ("tunnelDamp", "Tunnel Damp", 0.0f, 1.0f, 0.4f, {}, -1, "Darkens the tunnel feedback. High = softer, warmer ring.");
    add ("tunnelSpread", "Tunnel Spread", 0.0f, 1.0f, 0.2f, {}, -1, "Detunes the right side of the tunnel, up to one semitone. Gives width.");
    add ("tapeLength", "Tape Length", 0.25f, 4.0f, 1.0f, "beats", -1, "How long a tape stop takes to stop, in beats. It starts that long before the end of the bar.");

    group = "delay";
    add ("delayLowCut", "Delay Low Cut", 20.0f, 1000.0f, 120.0f, "Hz", 150.0f, "Removes low end from the repeats, so they do not muddy the kick.");
    add ("delayWobble", "Delay Wobble", 0.0f, 1.0f, 0.0f, {}, -1, "Tape-style pitch wobble on the repeats.");
    add ("delayDuck", "Delay Duck", 0.0f, 1.0f, 0.0f, {}, -1, "Lowers the repeats while the dry signal plays, so the break stays clear.");

    group = "reverb";
    add ("reverbPredelay", "Reverb Predelay", 0.0f, 200.0f, 10.0f, "ms", -1, "Gap before the reverb starts. Keeps the hits clear.");
    add ("reverbLowCut", "Reverb Low Cut", 20.0f, 1000.0f, 200.0f, "Hz", 200.0f, "Removes low end from the reverb input.");
    add ("reverbFreeze", "Reverb Freeze", 0.0f, 1.0f, 0.0f, {}, -1, "Above 0.5 the reverb holds its tail forever. Modulate it for drones.");

    for (int i = 0; i < kNumPlayheads; ++i)
    {
        group = "ph" + juce::String (i + 1);
        const juce::String n = "PH" + juce::String (i + 1) + " ";
        add (phId (i, "z"), n + "Probe Z", 0.0f, 1.0f, 0.6f, {}, -1,
             "Depth of the probe: back = quiet grains, front = loud grains. Z Weight sets how much depth counts. Shift-drag a probe cross to move it in depth.");
        add (phId (i, "zWeight"), n + "Z Weight", 0.0f, 1.0f, 0.5f, {}, -1,
             "How much depth counts when the probe catches. 0 = ignore depth (catch all loudness levels). 1 = full 3D distance.");
    }

    return s;
}

inline const std::vector<FloatSpec>& floatSpecsCached()
{
    static const std::vector<FloatSpec> s = floatSpecs();
    return s;
}

inline const juce::StringArray& destinationIds()
{
    static const juce::StringArray ids = []
    {
        juce::StringArray a;
        for (auto& f : floatSpecsCached())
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
inline juce::StringArray fxAlgoNames()
{
    return { "1 F>D>T>Y>R", "2 D>F>T>Y>R", "3 Y>R>F>D>T", "4 F>D>Y>R>T",
             "5 R>Y>T>D>F", "6 F>D>T | Y>R", "7 dry | F>D | T>Y>R", "8 F | D | T | Y | R" };
}
inline juce::StringArray driveTypeNames() { return { "Soft", "Hard", "Fold", "Tube" }; }

inline juce::StringArray filterTypeNames() { return { "Off", "Low-pass", "Band-pass", "High-pass" }; }
inline juce::StringArray delayTimeNames()  { return { "1/16", "1/8", "1/8 dot", "1/4", "1/4 dot", "1/2", "1 bar" }; }
inline double delayTimeBeats (int i)       { static const double b[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0 }; return b[juce::jlimit (0, 6, i)]; }

/** Where the S&H and Smooth LFO shapes get their held value. */
enum ShSource { ShRandom = 0, ShCaughtX, ShCaughtY, ShCaughtZ, ShCaughtSpeed, ShProbeX, ShProbeY, ShEnergy };
inline juce::StringArray shSourceNames()
{
    return { "Random", "Caught X (time)", "Caught Y (bright)", "Caught Z (loud)", "Caught speed",
             "Probe X", "Probe Y", "Cloud energy" };
}
inline juce::StringArray probeNames() { return { "PH1", "PH2", "PH3", "PH4" }; }

inline juce::StringArray sampleSourceNames()
{
    juce::StringArray a { "All" };
    for (int i = 0; i < kNumSamples; ++i) a.add ("S" + juce::String (i + 1));
    return a;
}

//==============================================================================
// UI group + help for every parameter (floats and choices)
struct ParamMeta { juce::String group, help; };

inline const std::map<juce::String, ParamMeta>& paramMetaMap()
{
    static const std::map<juce::String, ParamMeta> m = []
    {
        std::map<juce::String, ParamMeta> r;
        for (auto& f : floatSpecsCached())
            r[f.id] = { f.group, f.help };

        r["quantize"] = { "global", "Grid for retriggers. Each tick, each playhead may jump, loop or keep playing." };
        r["runMode"]  = { "global", "Free = always runs. Transport = runs while the host plays. Gate = runs while you hold a note." };
        r["filterType"] = { "filter", "Filter type. Off = no filter." };
        r["driveType"]  = { "drive", "Drive curve. Soft = smooth tanh. Hard = clipping. Fold = wave folding (metallic). Tube = asymmetric, warm." };
        for (int i = 0; i < kNumPlayheads; ++i)
        {
            r[phId (i, "mute")] = { "ph" + juce::String (i + 1) + "_ms", "Mute this playhead. Its probe still moves and kicks points." };
            r[phId (i, "solo")] = { "ph" + juce::String (i + 1) + "_ms", "Solo this playhead. When any playhead is soloed, only soloed playheads sound." };
        }
        for (int i = 0; i < kNumSamples; ++i)
        {
            r["smp" + juce::String (i + 1) + "_mute"] = { "samples_ms", "Mute this sample. Probes ignore its points and its grains are silent." };
            r["smp" + juce::String (i + 1) + "_solo"] = { "samples_ms", "Solo this sample. When any sample is soloed, only soloed samples are caught and heard." };
        }
        r["delayTime"]  = { "delay", "Delay time, synced to the tempo." };
        r["snap"]     = { "global", "Off = a jump plays the caught grain itself, so each point is its own sound. On = it plays from the start of that grain's slice (tighter, but many points share one sound)." };

        for (int i = 0; i < kNumPlayheads; ++i)
            r[phId (i, "source")] = { "ph" + juce::String (i + 1),
                                      "Which sample this playhead plays. All = it catches points from every sample and follows S1 in sequence." };

        for (int i = 0; i < kNumLfos; ++i)
        {
            const juce::String g = "lfo" + juce::String (i + 1);
            r[lfoId (i, "shape")] = { g, "LFO wave shape. S&H and Smooth hold a new value each cycle. S&H Source sets where the value comes from." };
            r[lfoId (i, "shSrc")] = { g, "Where S&H and Smooth take their value from. Caught X/Y/Z = the position of the point that the selected "
                                         "probe holds (time, brightness, loudness). Caught speed = how fast that point moves. Random = dice." };
            r[lfoId (i, "shProbe")] = { g, "Which playhead's probe the S&H reads." };
            r[lfoId (i, "sync")]  = { g, "Free = use Rate in Hz. Other values lock the LFO cycle to the beat." };
        }
        for (int i = 0; i < kNumSlots; ++i)
        {
            r[slotId (i, "src")] = { "matrix", "Modulation source for this slot." };
            r[slotId (i, "dst")] = { "matrix", "The parameter that this slot changes." };
            r[slotId (i, "amt")] = { "matrix", "How much the source moves the destination. Negative = opposite direction. Double-click = 0." };
        }
        return r;
    }();
    return m;
}

inline ParamMeta paramMeta (const juce::String& id)
{
    const auto& m = paramMetaMap();
    auto it = m.find (id);
    return it != m.end() ? it->second : ParamMeta {};
}

//==============================================================================
inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto& specs = floatSpecsCached();

    for (auto& f : specs)
    {
        auto attrs = AudioParameterFloatAttributes().withLabel (f.unit);
        if (f.id == "fxAlgo")
            attrs = attrs.withStringFromValueFunction ([] (float v, int) { return fxAlgoNames()[juce::jlimit (0, kNumFxAlgos - 1, (int) std::lround (v))]; })
                         .withValueFromStringFunction ([] (const String& t)
                                                       {
                                                           const int n = t.getIntValue();
                                                           return (float) juce::jlimit (0, kNumFxAlgos - 1, n > 0 ? n - 1 : 0);
                                                       });
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { f.id, 1 }, f.name, f.range, f.def, attrs));
    }

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "quantize", 1 }, "Quantize", quantizeNames(), 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "runMode", 1 }, "Run Mode", runModeNames(), 0));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { "snap", 1 }, "Snap Onsets", false));

    for (int i = 0; i < kNumLfos; ++i)
    {
        const String n = "LFO " + String (i + 1);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "shape"), 1 }, n + " Shape", lfoShapeNames(), i == 3 ? 4 : i % 6));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "sync"), 1 },  n + " Sync",  lfoSyncNames(),
                                                            i == 0 ? 2 : (i == 3 ? 5 : 0)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "shSrc"), 1 }, n + " S&H Source", shSourceNames(),
                                                            i == 3 ? (int) ShCaughtY : (int) ShRandom));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { lfoId (i, "shProbe"), 1 }, n + " S&H Probe", probeNames(), 0));
    }
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "filterType", 1 }, "Filter Type", filterTypeNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "delayTime", 1 }, "Delay Time", delayTimeNames(), 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "driveType", 1 }, "Drive Type", driveTypeNames(), 0));
    for (int i = 0; i < kNumPlayheads; ++i)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { phId (i, "mute"), 1 }, "PH" + String (i + 1) + " Mute", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { phId (i, "solo"), 1 }, "PH" + String (i + 1) + " Solo", false));
    }
    for (int i = 0; i < kNumSamples; ++i)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "smp" + String (i + 1) + "_mute", 1 }, "S" + String (i + 1) + " Mute", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { "smp" + String (i + 1) + "_solo", 1 }, "S" + String (i + 1) + " Solo", false));
    }

    for (int i = 0; i < kNumPlayheads; ++i)
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { phId (i, "source"), 1 },
                                                            "PH" + String (i + 1) + " Source", sampleSourceNames(), 0));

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
                         { SrcLfo2,        "attractX", 0.3f  },
                         { SrcLfo4,        "filterCutoff", 0.25f } };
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
