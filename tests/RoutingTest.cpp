// Effect routing test: per-sample Pre / Post levels and per-sample / per-playhead effect switches.
// With the default settings the engine makes no random choices, so renders can be compared sample by sample:
// "skip block X" must sound exactly like "block X off" for that grain, and nothing else must change.

#include "PluginProcessor.h"
#include <chrono>

namespace
{
juce::File routingBreak()
{
    static juce::File f = []
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_route_break.wav");
        const double sr = 44100.0;
        juce::AudioBuffer<float> b (2, (int) (sr * 4.0));
        juce::Random rng (7);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / sr;
            const double env = std::exp (-std::fmod (t, 0.25) * 18.0);
            const float v = (float) (0.5 * env * (std::sin (2.0 * juce::MathConstants<double>::pi * 90.0 * t) + 0.3 * (rng.nextFloat() * 2.0 - 1.0)));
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
void setB (BreakCloudProcessor& p, const juce::String& id, bool v) { p.apvts.getParameter (id)->setValueNotifyingHost (v ? 1.0f : 0.0f); }

struct Render { juce::AudioBuffer<float> out; int maxRoutes = 0; double seconds = 0.0; };

Render render (int numSamples, std::function<void (BreakCloudProcessor&)> setup, double seconds = 4.0)
{
    constexpr double sr = 48000.0;
    constexpr int block = 256;
    std::unique_ptr<BreakCloudProcessor> p (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (0, 2, sr, block);
    p->prepareToPlay (sr, block);
    for (int s = 0; s < numSamples; ++s) p->setSlotFile (s, routingBreak(), false);
    for (int s = 0; s < numSamples; ++s) p->setSlotBeats (s, 8);
    setP (*p, "runMode", 0.0f);
    if (setup) setup (*p);

    const int blocks = (int) (sr * seconds / block);
    Render r;
    r.out.setSize (2, blocks * block);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        buf.clear();
        p->processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) r.out.copyFrom (c, b * block, buf, c, 0, block);
        r.maxRoutes = std::max (r.maxRoutes, p->vis.activeRoutes.load());
    }
    r.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return r;
}

double rms (const juce::AudioBuffer<float>& b)
{
    double s = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) s += b.getSample (c, i) * b.getSample (c, i);
    return std::sqrt (s / (b.getNumChannels() * (double) b.getNumSamples()));
}

double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    double m = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < a.getNumSamples(); ++i) m = std::max (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return m;
}

void wetSetup (BreakCloudProcessor& p)
{
    setP (p, "reverbMix", 0.8f); setP (p, "reverbSize", 0.9f);
    setP (p, "drive", 0.8f); setP (p, "driveType", 1.0f);
}
} // namespace

int runRoutingTests()
{
    std::printf ("\n--- effect routing ---\n");
    int fails = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; };

    // ---- Levels ----
    const auto plain = render (1, {});
    const auto pre = render (1, [] (auto& p) { setP (p, "smp1_pre", -12.0f); });
    const auto post = render (1, [] (auto& p) { setP (p, "smp1_post", -12.0f); });
    std::printf ("     rms plain %.4f  pre -12 dB %.4f  post -12 dB %.4f\n", rms (plain.out), rms (pre.out), rms (post.out));
    check (std::abs (rms (pre.out) / rms (plain.out) - 0.251) < 0.02, "Pre -12 dB with no effects: level x 0.25");
    check (std::abs (rms (post.out) / rms (plain.out) - 0.251) < 0.02, "Post -12 dB with no effects: level x 0.25");

    const auto driven = render (1, [] (auto& p) { setP (p, "drive", 1.0f); setP (p, "driveType", 1.0f); });
    const auto drivenPre = render (1, [] (auto& p) { setP (p, "drive", 1.0f); setP (p, "driveType", 1.0f); setP (p, "smp1_pre", -12.0f); });
    const auto drivenPost = render (1, [] (auto& p) { setP (p, "drive", 1.0f); setP (p, "driveType", 1.0f); setP (p, "smp1_post", -12.0f); });
    std::printf ("     hard drive: rms %.4f  pre -12 %.4f  post -12 %.4f\n", rms (driven.out), rms (drivenPre.out), rms (drivenPost.out));
    check (rms (drivenPre.out) / rms (driven.out) > 0.6, "with hard drive, Pre -12 dB mostly changes the drive amount, not the level");
    check (std::abs (rms (drivenPost.out) / rms (driven.out) - 0.251) < 0.02, "with hard drive, Post -12 dB is a clean level change");

    const auto silent = render (1, [] (auto& p) { wetSetup (p); setP (p, "smp1_post", -36.0f); });
    check (rms (silent.out) < 1e-6, "Post at -36 dB silences the sample, its reverb tail included");

    // ---- Switches: skipping a block = that block off, for that grain only ----
    const auto wet = render (1, wetSetup);
    const auto noDrive = render (1, [] (auto& p) { wetSetup (p); setP (p, "drive", 0.0f); });
    const auto noVerb = render (1, [] (auto& p) { wetSetup (p); setP (p, "reverbMix", 0.0f); });
    const auto dry = render (1, [] (auto& p) { wetSetup (p); setP (p, "drive", 0.0f); setP (p, "reverbMix", 0.0f); });

    const auto skipD = render (1, [] (auto& p) { wetSetup (p); setB (p, "smp1_fxD", false); });
    const auto skipR = render (1, [] (auto& p) { wetSetup (p); setB (p, "smp1_fxR", false); });
    const auto headSkipR = render (1, [] (auto& p) { wetSetup (p); setB (p, "ph1_fxR", false); });
    const auto skipAll = render (1, [] (auto& p) { wetSetup (p); for (auto b : { "F", "D", "T", "Y", "R" }) setB (p, juce::String ("smp1_fx") + b, false); });

    std::printf ("     diff skipD vs drive off %.2e   skipR vs reverb off %.2e   head skipR %.2e   skip all vs dry %.2e   wet vs dry %.3f\n",
                 maxDiff (skipD.out, noDrive.out), maxDiff (skipR.out, noVerb.out), maxDiff (headSkipR.out, noVerb.out),
                 maxDiff (skipAll.out, dry.out), maxDiff (wet.out, dry.out));
    check (maxDiff (wet.out, dry.out) > 0.05, "(the effects really change the sound)");
    check (maxDiff (skipD.out, noDrive.out) < 1e-5, "sample S1 skips Drive: identical to Drive off, the reverb stays");
    check (maxDiff (skipR.out, noVerb.out) < 1e-5, "sample S1 skips Reverb: identical to Reverb off, the drive stays");
    check (maxDiff (headSkipR.out, noVerb.out) < 1e-5, "playhead PH1 skips Reverb: identical to Reverb off");
    check (maxDiff (skipAll.out, dry.out) < 1e-5, "S1 skips all 5 blocks: identical to the dry sample");

    // ---- Two samples, one skips the reverb: two routes, both parts correct ----
    auto twoHeads = [] (BreakCloudProcessor& p)
    {
        wetSetup (p);
        setP (p, "ph2_level", 1.0f);
        setP (p, "ph1_source", 1.0f);   // S1
        setP (p, "ph2_source", 2.0f);   // S2
    };
    const auto both = render (2, twoHeads);
    const auto mixed = render (2, [&] (auto& p) { twoHeads (p); setB (p, "smp2_fxR", false); });
    const auto onlyS1 = render (2, [&] (auto& p) { twoHeads (p); setB (p, "smp2_mute", true); });
    const auto onlyS2dry = render (2, [&] (auto& p) { twoHeads (p); setB (p, "smp1_mute", true); setP (p, "reverbMix", 0.0f); });
    juce::AudioBuffer<float> sum (onlyS1.out);
    for (int c = 0; c < 2; ++c) sum.addFrom (c, 0, onlyS2dry.out, c, 0, sum.getNumSamples());
    std::printf ("     two samples: routes %d (mixed %d)   mixed vs (S1 wet + S2 dry) %.2e   mixed vs both wet %.3f\n",
                 both.maxRoutes, mixed.maxRoutes, maxDiff (mixed.out, sum), maxDiff (mixed.out, both.out));
    {
        // Without switches, the two-sample output is the sum of each sample alone (each sample has its own route)
        const auto onlyS2wet = render (2, [&] (auto& p) { twoHeads (p); setB (p, "smp1_mute", true); });
        juce::AudioBuffer<float> sumWet (onlyS1.out);
        for (int c = 0; c < 2; ++c) sumWet.addFrom (c, 0, onlyS2wet.out, c, 0, sumWet.getNumSamples());
        check (maxDiff (both.out, sumWet) < 1e-4, "two samples, all effects on: output = S1 alone + S2 alone");
    }
    check (mixed.maxRoutes >= 2, "two samples get two routes");
    check (maxDiff (mixed.out, sum) < 1e-4, "S2 skips Reverb, S1 keeps it: output = S1 wet + S2 dry");
    check (maxDiff (mixed.out, both.out) > 0.01, "(and that differs from both wet)");

    // ---- CPU with everything on: 8 samples, 4 playheads, every effect ----
    const auto heavy = render (8, [] (auto& p)
    {
        for (int i = 0; i < 4; ++i) { setP (p, bc::phId (i, "level"), 0.8f); setP (p, bc::phId (i, "source"), (float) (i * 2 + 1)); setP (p, bc::phId (i, "voices"), 2.0f); }
        setP (p, "amen", 0.7f); setP (p, "ph1_catch", 0.2f);
        setP (p, "filterType", 1.0f); setP (p, "filterCutoff", 3000.0f); setP (p, "drive", 0.5f); setP (p, "tunnel", 0.3f);
        setP (p, "delayMix", 0.3f); setP (p, "reverbMix", 0.3f);
    }, 4.0);
    std::printf ("     heavy load: %d routes, %.2f s to render 4 s (%.0f %% of real time, %s build)\n",
                 heavy.maxRoutes, heavy.seconds, 100.0 * heavy.seconds / 4.0,
                #if JUCE_DEBUG
                 "debug"
                #else
                 "release"
                #endif
                 );
    check (heavy.seconds < 4.0, "heavy load renders faster than real time");

    std::printf ("--- %d routing failures ---\n", fails);
    return fails;
}
