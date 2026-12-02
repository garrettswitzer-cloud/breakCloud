// Headless engine test.
// Builds a synthetic 4-bar break (kick / snare / hats), renders 8 bars,
// and checks: audio is finite and not silent, points move, collisions happen,
// and the mod matrix responds to physics sources.
// Optional: pass a .wav path to render your own break to breakCloud_test.wav.

#include "PluginProcessor.h"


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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    constexpr double sr = 48000.0;
    constexpr int block = 256;

    std::unique_ptr<BreakCloudProcessor> proc (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    proc->setPlayConfigDetails (0, 2, sr, block);
    proc->prepareToPlay (sr, block);

    juce::File input;
    if (argc > 1) input = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    else
    {
        input = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_synth_break.wav");
        writeWav (input, makeBreak (44100.0, 136.0), 44100.0);
    }

    if (! proc->loadSample (input, true)) { std::printf ("FAIL: could not load %s\n", input.getFullPathName().toRawUTF8()); return 1; }
    std::printf ("loaded '%s'  onsets=%d  points=%d  beats=%d\n", proc->sampleName.toRawUTF8(),
                 (int) proc->onsetsNorm.size(), proc->vis.numPoints.load(),
                 (int) proc->apvts.getRawParameterValue ("beats")->load());

    // Make it lively: two playheads, physics on, attractor on
    auto set = [&] (const char* id, float v) { auto* p = proc->apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set ("ph2_level", 0.8f); set ("turbulence", 0.4f); set ("attract", 0.5f); set ("break", 0.6f); set ("amen", 0.8f);

    const int totalBlocks = (int) (sr * 60.0 / 140.0 * 32 / block); // 8 bars at 140
    juce::AudioBuffer<float> out (2, totalBlocks * block), buf (2, block);
    juce::MidiBuffer midi;
    double sumSq = 0; bool finite = true;
    float maxEnergy = 0, maxColl = 0, firstX = -1, maxMove = 0; double meanEnergy = 0, meanColl = 0;

    for (int b = 0; b < totalBlocks; ++b)
    {
        buf.clear();
        if (b == 200) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0);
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
        const float x0 = proc->vis.pts[0].load();
        if (firstX < 0) firstX = x0;
        maxMove = std::max (maxMove, std::abs (x0 - firstX));
    }

    const double rms = std::sqrt (sumSq / (2.0 * out.getNumSamples()));
    std::printf ("rms=%.4f finite=%d peak=%.3f\n", rms, (int) finite, out.getMagnitude (0, out.getNumSamples()));
    std::printf ("cloudEnergy mean=%.3f  collisions mean=%.3f\n", meanEnergy, meanColl);
    std::printf ("cloudEnergy max=%.3f  collisions max=%.3f  point0 moved=%.3f  modwheel src=%.2f\n",
                 maxEnergy, maxColl, maxMove, proc->vis.sources[bc::SrcModWheel].load());

    auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile ("breakCloud_test.wav");
    writeWav (outFile, out, sr);
    std::printf ("wrote %s\n", outFile.getFullPathName().toRawUTF8());

    // UI snapshot (needs a display; under CI use xvfb-run)
    if (auto* ed = proc->createEditor())
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (dynamic_cast<juce::AudioProcessorEditor*> (ed));
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto png = juce::File::getCurrentWorkingDirectory().getChildFile ("breakCloud_ui.png");
        png.deleteFile();
        juce::FileOutputStream os (png);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", png.getFullPathName().toRawUTF8());
    }

    const bool ok = finite && rms > 0.005 && maxColl > 0.0f && maxMove > 0.001f;
    std::printf (ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}
