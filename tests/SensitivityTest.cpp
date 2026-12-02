// Control sensitivity test.
// Each scenario makes a fresh breakCloud, loads a synthetic break, sets some
// parameters, renders 8 bars and records what playhead 1 played:
//   distinct  = how many different cloud points voice 1 sounded
//   jumps     = how often the playback position jumped (not a normal step forward)
//   meanX     = average time position (0..1) of the sounded points
//   rms       = output level
// Then it checks that each control changes something, and that the defaults
// play the sample straight through.

#include "PluginProcessor.h"
#include <set>
#include <functional>

namespace
{
juce::AudioBuffer<float> makeBreak (double sr, double bpm)
{
    const int beatLen = (int) (sr * 60.0 / bpm);
    juce::AudioBuffer<float> b (2, beatLen * 16);
    b.clear();
    juce::Random rng (1);
    auto hit = [&] (int at, int len, auto&& gen)
    {
        for (int i = 0; i < len && at + i < b.getNumSamples(); ++i)
        {
            const float v = gen (i);
            b.addSample (0, at + i, v);
            b.addSample (1, at + i, v);
        }
    };
    for (int step = 0; step < 64; ++step)
    {
        const int at = step * beatLen / 4;
        if (step % 8 == 0 || step % 16 == 10)
            hit (at, (int) (0.25 * sr), [&] (int i) { const double t = i / sr; return (float) (0.9 * std::sin (2 * juce::MathConstants<double>::pi * (50 + 90 * std::exp (-t * 30)) * t) * std::exp (-t * 12)); });
        if (step % 8 == 4)
            hit (at, (int) (0.2 * sr), [&] (int i) { const double t = i / sr; return (float) ((rng.nextFloat() * 2 - 1) * 0.6 * std::exp (-t * 18) + 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 190 * t) * std::exp (-t * 25)); });
        hit (at, (int) (0.04 * sr), [&] (int i) { return (rng.nextFloat() * 2 - 1) * 0.25f * std::exp (-(float) i / (float) (0.01 * sr)); });
    }
    return b;
}

struct Stats { int distinct = 0, jumps = 0; double meanX = 0, rms = 0, zcr = 0; };

juce::File breakFile()
{
    static juce::File f = []
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_sens_break.wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        juce::WavAudioFormat wav;
        auto audio = makeBreak (44100.0, 136.0);
        if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        return file;
    }();
    return f;
}

Stats run (const char* name, std::function<void (BreakCloudProcessor&)> setup, std::function<void (juce::MidiBuffer&, int)> midiAt = {})
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    std::unique_ptr<BreakCloudProcessor> proc (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    proc->setPlayConfigDetails (0, 2, sr, block);
    proc->prepareToPlay (sr, block);
    proc->addSamples ({ breakFile() });
    if (auto* rm = proc->apvts.getParameter ("runMode")) rm->setValueNotifyingHost (0.0f);  // Free: no host transport here
    if (setup) setup (*proc);

    const int blocks = (int) (sr * 60.0 / 140.0 * 32 / block);   // 8 bars at 140 bpm (Int BPM default)
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    std::set<int> pts;
    int lastPt = -1;
    Stats st;
    double sumX = 0, sumSq = 0;
    long long crossings = 0;
    float prev = 0.0f;
    int nX = 0;
    constexpr int F = bc::VisualState::pointFields;

    for (int b = 0; b < blocks; ++b)
    {
        buf.clear();
        midi.clear();
        if (midiAt) midiAt (midi, b);
        proc->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < block; ++i) sumSq += buf.getSample (c, i) * buf.getSample (c, i);
        for (int i = 0; i < block; ++i)
        {
            const float v = buf.getSample (0, i);
            if ((v > 0.001f && prev <= 0.001f) || (v < -0.001f && prev >= -0.001f)) ++crossings;
            if (std::abs (v) > 0.001f) prev = v;
        }

        const int pt = proc->vis.playPt[0].load();
        if (pt >= 0)
        {
            pts.insert (pt);
            sumX += proc->vis.pts[(size_t) (pt * F)].load(); ++nX;
            // A normal step forward moves 0..3 points per block; anything else is a jump
            if (lastPt >= 0 && (pt < lastPt || pt > lastPt + 3)) ++st.jumps;
            lastPt = pt;
        }
    }
    st.distinct = (int) pts.size();
    st.meanX = nX > 0 ? sumX / nX : -1;
    st.rms = std::sqrt (sumSq / (2.0 * blocks * block));
    st.zcr = (double) crossings / ((double) blocks * block / sr);   // crossings per second (rises with pitch)
    std::printf ("%-34s distinct=%4d  jumps=%4d  meanX=%.3f  rms=%.4f  zcr=%6.0f/s\n", name, st.distinct, st.jumps, st.meanX, st.rms, st.zcr);
    return st;
}

void set (BreakCloudProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}
} // namespace

int runSensitivity()
{
    std::printf ("\n--- control sensitivity ---\n");
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; };

    const auto base = run ("defaults", {});
    check (base.distinct > 300 && base.jumps <= 8, "defaults play the sample straight through (many points, few jumps)");

    auto heldNote = [] (juce::MidiBuffer& m, int b) { if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); };

    const auto held = run ("defaults + held C3 note", {}, heldNote);
    check (held.distinct > 300 && held.jumps <= 10, "a held note (Trigger mode) jumps once, then the sample plays on");

    const auto amen = run ("amen 1", [] (auto& p) { set (p, "amen", 1.0f); });
    check (amen.jumps > base.jumps + 20, "Amen makes the playhead jump to caught points");

    const auto amenHeld = run ("amen 1 + held C3 note", [] (auto& p) { set (p, "amen", 1.0f); }, heldNote);
    check (amenHeld.jumps > 20, "a held note does not stop the cloud from working");

    const auto hold = run ("amen 1 + held note, Note Mode Hold", [] (auto& p)
                           { set (p, "amen", 1.0f); p.apvts.getParameter ("noteMode")->setValueNotifyingHost (1.0f); }, heldNote);
    check (hold.jumps <= 10, "Note Mode Hold keeps the playhead on the slice (by design)");

    const auto halfJump = run ("amen 1, PH1 jump 0.3", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_jump", 0.3f); });
    check (halfJump.jumps < amen.jumps && halfJump.jumps > base.jumps, "Jump scales how often the playhead follows the probe");

    const auto amenX = run ("amen 1, probe X 0.8, orbit 0", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_x", 0.8f); set (p, "ph1_orbit", 0.0f); });
    const auto amenX2 = run ("amen 1, probe X 0.2, orbit 0", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_x", 0.2f); set (p, "ph1_orbit", 0.0f); });
    check (amenX.meanX - amenX2.meanX > 0.2, "Probe X moves where in the sample the playhead plays");

    const auto grav = run ("amen 1, orbit 0, gravity 1", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_orbit", 0.0f); set (p, "gravity", 1.0f); });
    const auto still = run ("amen 1, orbit 0", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_orbit", 0.0f); });
    check (std::abs (grav.meanX - still.meanX) > 0.01 || std::abs (grav.distinct - still.distinct) > 5, "Gravity changes which grains are caught");

    const auto turb = run ("amen 1, orbit 0, turbulence 1", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_orbit", 0.0f); set (p, "turbulence", 1.0f); });
    check (turb.distinct > still.distinct + 5, "Turbulence makes the probe catch more different grains");

    const auto pitch = run ("pitch +12", [] (auto& p) { set (p, "ph1_pitch", 12.0f); });
    check (pitch.jumps > base.jumps, "Pitch changes playback (faster, more wraps)");

    const auto dens = run ("density 0", [] (auto& p) { set (p, "ph1_density", 0.0f); });
    check (dens.rms > base.rms * 0.5 && dens.distinct > 300, "Density 0 still plays (starts once, then runs on)");

    const auto densAmen = run ("amen 1, density 0.2", [] (auto& p) { set (p, "amen", 1.0f); set (p, "ph1_density", 0.2f); });
    check (densAmen.jumps < amen.jumps, "Density sets how often the playhead retriggers");

    // Gravity pulls every point down; Warp Pitch turns that displacement into lower pitch
    const auto warp = run ("gravity 0.5, warp pitch 1", [] (auto& p) { set (p, "gravity", 0.5f); set (p, "warpPitch", 1.0f); });
    const auto noWarp = run ("gravity 0.5", [] (auto& p) { set (p, "gravity", 0.5f); });
    check (warp.zcr < noWarp.zcr * 0.9, "Warp Pitch lowers the pitch of points that gravity pulls down");
    check (std::abs (noWarp.zcr - base.zcr) < base.zcr * 0.05, "without Warp, physics alone does not change the plain playback");

    const auto quiet = run ("level 0", [] (auto& p) { set (p, "ph1_level", 0.0f); });
    check (quiet.rms < base.rms * 0.05, "Level 0 silences playhead 1");

    std::printf ("--- %d sensitivity failures ---\n", fails);
    return fails;
}
