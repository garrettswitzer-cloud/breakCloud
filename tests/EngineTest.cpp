// Headless engine test.
// Builds a synthetic 4-bar break (kick / snare / hats), renders 8 bars,
// and checks: audio is finite and not silent, points move, collisions happen,
// and the mod matrix responds to physics sources.
// Optional: pass a .wav path to render your own break to breakCloud_test.wav.

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <set>


static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& audio, double sr)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr)
                                              .withNumChannels (audio.getNumChannels()).withBitsPerSample (24));
    if (w != nullptr)
        w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

static juce::AudioBuffer<float> makeBreak (double sr, double bpm)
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

int runSensitivity();
int runLoadingTests();
int runRoutingTests();
int runPlayTests();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 1 && juce::String (argv[1]) == "--sens")
        return runSensitivity() == 0 ? 0 : 1;
    if (argc > 1 && juce::String (argv[1]) == "--load")
        return runLoadingTests() == 0 ? 0 : 1;
    if (argc > 1 && juce::String (argv[1]) == "--route")
        return runRoutingTests() == 0 ? 0 : 1;
    if (argc > 1 && juce::String (argv[1]) == "--play")
        return runPlayTests() == 0 ? 0 : 1;
    constexpr double sr = 48000.0;
    constexpr int block = 256;

    std::unique_ptr<BreakCloudProcessor> proc (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    proc->setPlayConfigDetails (0, 2, sr, block);
    proc->prepareToPlay (sr, block);
    std::printf ("host parameters=%d  matrix destinations=%d\n", (int) proc->getParameters().size(), bc::destinationIds().size());

    juce::File input;
    if (argc > 1) input = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    else
    {
        input = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_synth_break.wav");
        writeWav (input, makeBreak (44100.0, 136.0), 44100.0);
    }

    // Second sample: the same break at a different tempo, so the pool has 2 slots
    auto input2 = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_synth_break_2.wav");
    writeWav (input2, makeBreak (44100.0, 172.0), 44100.0);

    juce::Array<juce::File> files { input, input2 };
    const int loaded = proc->addSamples (files);
    if (loaded < 1) { std::printf ("FAIL: could not load %s\n", input.getFullPathName().toRawUTF8()); return 1; }
    for (int s = 0; s < bc::kNumSamples; ++s)
        if (proc->slotInfo[(size_t) s].used())
            std::printf ("slot %d '%s'  onsets=%d  beats=%d\n", s + 1, proc->slotInfo[(size_t) s].name.toRawUTF8(),
                         (int) proc->slotInfo[(size_t) s].onsetsNorm.size(), proc->slotBeats[(size_t) s].load());

    // Make it lively: two playheads, physics on, attractor on
    auto set = [&] (const char* id, float v) { auto* p = proc->apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("ph2_level", 0.8f); set ("turbulence", 0.4f); set ("attract", 0.5f); set ("break", 0.6f); set ("amen", 0.8f);
    // The matrix starts empty (0.4.1). Route LFO 1 to PH1 Probe Y here, to test the live modulation display.
    if (auto* src = proc->apvts.getParameter ("mod1_src")) src->setValueNotifyingHost (src->convertTo0to1 ((float) bc::SrcLfo1));
    if (auto* dst = proc->apvts.getParameter ("mod1_dst")) dst->setValueNotifyingHost (dst->convertTo0to1 ((float) (bc::destinationIds().indexOf ("ph1_y") + 1)));
    set ("mod1_amt", 0.25f);
    set ("kick", 0.5f); set ("ph2_jump", 1.0f);
    set ("ph2_voices", 4.0f); set ("ph2_spray", 0.3f); set ("ph2_catch", 0.12f);
    if (auto* src = proc->apvts.getParameter ("ph1_source")) src->setValueNotifyingHost (src->convertTo0to1 (1.0f)); // PH1 plays S1 only

    const int totalBlocks = (int) (sr * 60.0 / 140.0 * 32 / block); // 8 bars at 140
    juce::AudioBuffer<float> out (2, totalBlocks * block), buf (2, block);
    juce::MidiBuffer midi;
    double sumSq = 0; bool finite = true;
    float maxEnergy = 0, maxColl = 0, firstX = -1, maxMove = 0; double meanEnergy = 0, meanColl = 0;
    int maxVoicesSeen = 0; bool slot2Played = false; float maxModDelta = 0;
    int playPtSeen = 0; std::set<int> lfo4Values; float fxPeak = 0;
    const int dY = bc::destinationIds().indexOf ("ph1_y");

    for (int b = 0; b < totalBlocks; ++b)
    {
        buf.clear();
        if (b == 200) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0);
        if (b == totalBlocks / 2)
        {
            // Second half: the full effects chain
            if (auto* ft = proc->apvts.getParameter ("filterType")) ft->setValueNotifyingHost (ft->convertTo0to1 (1.0f));
            set ("filterCutoff", 3000.0f); set ("filterRes", 0.5f);
            set ("drive", 0.6f); set ("crushBits", 8.0f); set ("crushRate", 0.3f);
            set ("delayMix", 0.4f); set ("delayFb", 0.6f); set ("reverbMix", 0.3f);
        }
        proc->processBlock (buf, midi);
        midi.clear();
        for (int c = 0; c < 2; ++c)
        {
            out.copyFrom (c, b * block, buf, c, 0, block);
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (c, i);
                finite = finite && std::isfinite (v);
                sumSq += v * v;
            }
        }
        maxEnergy = std::max (maxEnergy, proc->vis.sources[bc::SrcCloudEnergy].load());
        maxColl = std::max (maxColl, proc->vis.sources[bc::SrcCollisions].load());
        meanEnergy += proc->vis.sources[bc::SrcCloudEnergy].load() / totalBlocks;
        meanColl += proc->vis.sources[bc::SrcCollisions].load() / totalBlocks;
        int active = 0;
        for (int v = 0; v < bc::kMaxVoices; ++v)
        {
            const auto k = (size_t) (1 * bc::kMaxVoices + v);
            if (proc->vis.heads[k].load() >= 0.0f) { ++active; if (proc->vis.headSlot[k].load() == 1) slot2Played = true; }
        }
        maxVoicesSeen = std::max (maxVoicesSeen, active);
        for (int k = 0; k < bc::kNumPlayheads * bc::kMaxVoices; ++k)
            if (proc->vis.playPt[(size_t) k].load() >= 0) { ++playPtSeen; break; }
        lfo4Values.insert ((int) std::lround (proc->vis.sources[bc::SrcLfo4].load() * 1000.0f));
        if (b > totalBlocks / 2) fxPeak = std::max (fxPeak, buf.getMagnitude (0, block));
        const float base = proc->apvts.getParameter ("ph1_y")->getValue();
        maxModDelta = std::max (maxModDelta, std::abs (proc->vis.modNorm[(size_t) dY].load() - base));
        const float x0 = proc->vis.pts[0].load();
        if (firstX < 0) firstX = x0;
        maxMove = std::max (maxMove, std::abs (x0 - firstX));
    }

    const double rms = std::sqrt (sumSq / (2.0 * out.getNumSamples()));
    std::printf ("rms=%.4f finite=%d peak=%.3f\n", rms, (int) finite, out.getMagnitude (0, out.getNumSamples()));
    std::printf ("cloudEnergy mean=%.3f  collisions mean=%.3f\n", meanEnergy, meanColl);
    std::printf ("blocks with a sounding point=%d/%d  LFO4 cloud S&H distinct values=%d  fx peak=%.3f\n",
                 playPtSeen, totalBlocks, (int) lfo4Values.size(), fxPeak);
    std::printf ("points=%d  PH2 max voices=%d  PH2 played S2=%d  PH1 Y live mod delta=%.3f\n",
                 proc->vis.numPoints.load(), maxVoicesSeen, (int) slot2Played, maxModDelta);
    std::printf ("cloudEnergy max=%.3f  collisions max=%.3f  point0 moved=%.3f  modwheel src=%.2f\n",
                 maxEnergy, maxColl, maxMove, proc->vis.sources[bc::SrcModWheel].load());

    auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile ("breakCloud_test.wav");
    writeWav (outFile, out, sr);
    std::printf ("wrote %s\n", outFile.getFullPathName().toRawUTF8());

    //--------------------------------------------------------------------------
    // v0.4 checks: sample mute, every FX routing, audition
    auto setBool = [&] (const juce::String& id, bool v) { proc->apvts.getParameter (id)->setValueNotifyingHost (v ? 1.0f : 0.0f); };
    int s2AfterMute = 0;
    setBool ("smp2_mute", true);
    for (int b = 0; b < 400; ++b)
    {
        buf.clear(); proc->processBlock (buf, midi);
        if (b < 300) continue;   // let old voices finish
        for (int k = 0; k < bc::kNumPlayheads * bc::kMaxVoices; ++k)
            if (proc->vis.heads[(size_t) k].load() >= 0.0f && proc->vis.headSlot[(size_t) k].load() == 1) ++s2AfterMute;
    }
    setBool ("smp2_mute", false);

    bool algosFinite = true; float algoPeak = 0.0f; int algosSeen = 0;
    set ("tunnel", 0.4f); set ("reverbFreeze", 0.0f);
    for (int algo = 0; algo < bc::kNumFxAlgos; ++algo)
    {
        set ("fxAlgo", (float) algo);
        bool seen = false;
        for (int b = 0; b < 60; ++b)
        {
            buf.clear(); proc->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i) algosFinite = algosFinite && std::isfinite (buf.getSample (c, i));
            algoPeak = std::max (algoPeak, buf.getMagnitude (0, block));
            seen = seen || proc->vis.fxAlgo.load() == algo;
        }
        if (seen) ++algosSeen;
    }

    proc->auditionPoint (10);
    buf.clear(); proc->processBlock (buf, midi);
    const int auditioned = proc->vis.auditionPt.load();

    std::printf ("S2 voices after mute=%d  FX algos reached=%d/%d finite=%d peak=%.3f  audition point=%d\n",
                 s2AfterMute, algosSeen, bc::kNumFxAlgos, (int) algosFinite, algoPeak, auditioned);
    const bool ok4 = s2AfterMute == 0 && algosSeen == bc::kNumFxAlgos && algosFinite && algoPeak < 4.0f && auditioned == 10;
    set ("fxAlgo", 0.0f);

    // UI snapshot (needs a display; under CI use xvfb-run)
    proc->apvts.state.setProperty ("uiOpen", juce::SystemStats::getEnvironmentVariable ("BC_OPEN", "samples,global,ph1"), nullptr);
    // Picture options: BC_CLOUD=0 hides the cloud, BC_EXTRA=n adds n more samples (to see the sample view with many)
    proc->apvts.state.setProperty ("cloudVisible", juce::SystemStats::getEnvironmentVariable ("BC_CLOUD", "1") != "0", nullptr);
    for (int i = 0; i < juce::SystemStats::getEnvironmentVariable ("BC_EXTRA", "0").getIntValue(); ++i)
        proc->setSlotFile (2 + i, i % 2 == 0 ? input : input2, true);
    // BC_SET="smp1_start=20,smp2_pitch=-5" sets parameters (real values) for the picture
    for (auto& kv : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("BC_SET", ""), ",", ""))
        if (auto* prm = proc->apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false).trim()))
            prm->setValueNotifyingHost (prm->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    if (auto* ed = proc->createEditor())
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (dynamic_cast<juce::AudioProcessorEditor*> (ed));
        // Let the editor timers run once so the modulation display is filled in
        for (int i = 0; i < 20; ++i)
        {
            buf.clear(); proc->processBlock (buf, midi);
            if (auto* bce = dynamic_cast<BreakCloudEditor*> (editor.get())) bce->refreshNow();
        }
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto png = juce::File::getCurrentWorkingDirectory().getChildFile ("breakCloud_ui.png");
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", png.getFullPathName().toRawUTF8());
    }

    const bool ok = ok4 && finite && rms > 0.005 && maxColl > 0.0f && maxMove > 0.001f
                    && maxVoicesSeen > 1 && maxModDelta > 0.05f && (loaded < 2 || slot2Played)
                    && playPtSeen > totalBlocks / 2 && lfo4Values.size() > 4 && fxPeak > 0.01f && fxPeak < 4.0f;
    const int sensFails = runSensitivity() + runLoadingTests() + runRoutingTests() + runPlayTests();
    std::printf (ok && sensFails == 0 ? "PASS\n" : "FAIL\n");
    return ok && sensFails == 0 ? 0 : 1;
}
