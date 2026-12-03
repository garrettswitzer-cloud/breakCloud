// Trim, pitch and matrix size test (v0.7).
// Follows the position of playhead 1, voice 0 (as the UI sees it) while the engine plays a 4 s, 8-beat break at 120 BPM.
//   - trim: every played position is inside Start..End, also when the probes jump
//   - Varispeed: -12 st makes the loop twice as long, +12 st half as long, and the grains play at half / double speed
//   - Keep length: the loop keeps its length, the grains still play at half speed
//   - mod matrix slot 32 works (Macro 1 -> S1 Start)

#include "PluginProcessor.h"
#include <algorithm>

namespace
{
juce::File playBreak()
{
    static juce::File f = []
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_play_break.wav");
        const double sr = 44100.0;
        juce::AudioBuffer<float> b (2, (int) (sr * 4.0));
        juce::Random rng (11);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / sr;
            const double env = std::exp (-std::fmod (t, 0.25) * 18.0);
            const float v = (float) (0.5 * env * (std::sin (2.0 * juce::MathConstants<double>::pi * (80.0 + 40.0 * t) * t) + 0.3 * (rng.nextFloat() * 2.0 - 1.0)));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        juce::WavAudioFormat wav;
        if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return file;
    }();
    return f;
}

void setP (BreakCloudProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

struct Track
{
    std::vector<float> pos;   // normalised position of PH1 voice 0 after each block (-1 = idle)
    float lo = 2.0f, hi = -1.0f;
    int wraps = 0;            // the sequence started again from the trim start
    double medianSpeed = 0;   // file fractions per second while one grain plays
};

Track run (std::function<void (BreakCloudProcessor&)> setup, double seconds = 8.0)
{
    constexpr double sr = 48000.0;
    constexpr int block = 64;
    std::unique_ptr<BreakCloudProcessor> p (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (0, 2, sr, block);
    p->prepareToPlay (sr, block);
    p->setSlotFile (0, playBreak(), false);
    p->setSlotBeats (0, 8);
    setP (*p, "runMode", 0.0f);
    setP (*p, "bpm", 120.0f);
    if (setup) setup (*p);

    Track t;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    std::vector<double> speeds;
    const int blocks = (int) (sr * seconds / block);
    for (int b = 0; b < blocks; ++b)
    {
        buf.clear();
        p->processBlock (buf, midi);
        const float x = p->vis.heads[0].load();
        if (! t.pos.empty() && x >= 0.0f && t.pos.back() >= 0.0f)
        {
            const float d = x - t.pos.back();
            if (d > 0.0f && d < 0.01f) speeds.push_back (d / (block / sr));
        }
        t.pos.push_back (x);
        if (x >= 0.0f && b > 8) { t.lo = std::min (t.lo, x); t.hi = std::max (t.hi, x); }
    }
    // Wraps: the position falls by more than half of the played span
    const float span = t.hi - t.lo;
    float last = -1.0f;
    for (float x : t.pos)
    {
        if (x < 0.0f) continue;
        if (last >= 0.0f && last - x > span * 0.5f) ++t.wraps;
        last = x;
    }
    if (! speeds.empty())
    {
        std::nth_element (speeds.begin(), speeds.begin() + (long) speeds.size() / 2, speeds.end());
        t.medianSpeed = speeds[speeds.size() / 2];
    }
    return t;
}

int fails = 0;
void check (bool ok, const char* what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++fails;
}
} // namespace

int runPlayTests()
{
    std::printf ("--- trim / pitch / matrix test ---\n");
    fails = 0;

    // The file is 8 beats = 4 s at 120 BPM. Untrimmed, the loop is 4 s.
    const auto plain = run ({});
    std::printf ("     plain: range %.3f..%.3f  wraps %d  grain speed %.3f /s\n", plain.lo, plain.hi, plain.wraps, plain.medianSpeed);
    check (plain.lo < 0.05f && plain.hi > 0.95f, "default: the whole file plays");
    check (std::abs (plain.medianSpeed - 0.25) < 0.02, "default: grains play at the file speed (1/4 of the file per second)");

    auto trim = [] (BreakCloudProcessor& p) { setP (p, "smp1_start", 25.0f); setP (p, "smp1_end", 50.0f); };
    const auto t = run (trim);
    std::printf ("     trim 25-50 %%: range %.3f..%.3f  wraps %d\n", t.lo, t.hi, t.wraps);
    check (t.lo >= 0.249f && t.hi <= 0.501f, "trim 25-50 %: every position is inside the trim");
    check (t.lo < 0.27f && t.hi > 0.48f, "trim 25-50 %: the whole trimmed part plays");
    check (t.wraps >= 7 && t.wraps <= 9, "trim 25-50 %: loop = 2 beats (8 loops in 8 s), the tempo stays");

    const auto tj = run ([&] (BreakCloudProcessor& p)
    {
        trim (p);
        setP (p, "amen", 1.0f); setP (p, "ph1_jump", 1.0f); setP (p, "ph1_catch", 0.3f); setP (p, "ph1_voices", 4.0f);
    });
    std::printf ("     trim + jumps: range %.3f..%.3f\n", tj.lo, tj.hi);
    check (tj.lo >= 0.249f && tj.hi <= 0.501f, "trim 25-50 % with probe jumps: the probes only catch points inside the trim");

    const auto vd = run ([&] (auto& p) { trim (p); setP (p, "smp1_pitch", -12.0f); });
    const auto vu = run ([&] (auto& p) { trim (p); setP (p, "smp1_pitch", 12.0f); });
    const auto kd = run ([&] (auto& p) { trim (p); setP (p, "smp1_pitch", -12.0f); setP (p, "smp1_pitchMode", 1.0f); });
    std::printf ("     varispeed -12: wraps %d speed %.3f | +12: wraps %d speed %.3f | keep length -12: wraps %d speed %.3f\n",
                 vd.wraps, vd.medianSpeed, vu.wraps, vu.medianSpeed, kd.wraps, kd.medianSpeed);
    check (vd.wraps >= 3 && vd.wraps <= 5, "Varispeed -12 st: the loop is twice as long (4 loops in 8 s)");
    check (std::abs (vd.medianSpeed - 0.125) < 0.015, "Varispeed -12 st: grains play at half speed");
    check (vu.wraps >= 14 && vu.wraps <= 18, "Varispeed +12 st: the loop is half as long (16 loops in 8 s)");
    check (std::abs (vu.medianSpeed - 0.5) < 0.05, "Varispeed +12 st: grains play at double speed");
    check (kd.wraps >= 7 && kd.wraps <= 9, "Keep length -12 st: the loop keeps its length");
    check (std::abs (kd.medianSpeed - 0.125) < 0.015, "Keep length -12 st: grains play at half speed (lower pitch)");
    check (kd.lo >= 0.249f && kd.hi <= 0.501f && vd.lo >= 0.249f && vd.hi <= 0.501f, "pitched grains stay inside the trim");

    // Matrix slot 32: Macro 1 at 1 -> S1 Start +0.5 (50 %)
    const auto m = run ([] (BreakCloudProcessor& p)
    {
        setP (p, "mod32_src", (float) bc::sourceNames().indexOf ("Macro 1"));
        setP (p, "mod32_dst", (float) (bc::destinationIds().indexOf ("smp1_start") + 1));
        setP (p, "mod32_amt", 0.5f);
        setP (p, "macro1", 1.0f);
    });
    std::printf ("     matrix slot 32 -> S1 Start: range %.3f..%.3f\n", m.lo, m.hi);
    check (bc::kNumSlots == 32 && m.lo >= 0.495f, "mod matrix slot 32 modulates S1 Start");

    std::printf ("--- %d trim / pitch failures ---\n", fails);
    return fails;
}
