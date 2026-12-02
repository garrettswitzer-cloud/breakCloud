// Loading and session tests.
//  - Files that Live may hand over: unfinished WAV headers, 32-bit float, upper-case extension,
//    .asd analysis files, folders, text drops (paths and file:// URLs).
//  - Files that must fail with a clear reason: missing, not audio, all slots full.
//  - Sessions saved by older versions (v0.1 single path, v0.4 sample pool) and missing files.

#include "PluginProcessor.h"

namespace
{
juce::File testDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("bc_loading_test");
    d.deleteRecursively();
    d.createDirectory();
    return d;
}

juce::AudioBuffer<float> tone (double sr, double seconds, float freq)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        // Decaying clicks every 1/8 s, so onset detection has something to find
        const double t = i / sr;
        const double env = std::exp (-std::fmod (t, 0.125) * 30.0);
        const float v = (float) (0.6 * env * std::sin (2.0 * juce::MathConstants<double>::pi * freq * t));
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

void writeWav (const juce::File& f, const juce::AudioBuffer<float>& a, double sr, int bits)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
    juce::WavAudioFormat wav;
    if (auto w = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr)
                                                  .withNumChannels (a.getNumChannels()).withBitsPerSample (bits)))
        w->writeFromAudioSampleBuffer (a, 0, a.getNumSamples());
}

/** Writes a WAV by hand, with chosen RIFF and data sizes (to imitate a file that is still being written). */
void writeRawWav (const juce::File& f, const juce::AudioBuffer<float>& a, double sr, bool floatFmt,
                  juce::uint32 riffSize, juce::uint32 dataSize, bool extensible)
{
    juce::MemoryOutputStream m;
    const int ch = a.getNumChannels(), bits = floatFmt ? 32 : 16, bytes = bits / 8;
    m.write ("RIFF", 4); m.writeInt ((int) riffSize); m.write ("WAVE", 4);
    m.write ("fmt ", 4);
    m.writeInt (extensible ? 40 : 16);
    m.writeShort ((short) (extensible ? 0xFFFE : (floatFmt ? 3 : 1)));
    m.writeShort ((short) ch); m.writeInt ((int) sr); m.writeInt ((int) sr * ch * bytes);
    m.writeShort ((short) (ch * bytes)); m.writeShort ((short) bits);
    if (extensible)
    {
        m.writeShort (22); m.writeShort ((short) bits); m.writeInt (3);
        m.writeShort ((short) (floatFmt ? 3 : 1));   // sub-format GUID starts with the format code
        const juce::uint8 rest[14] = { 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 };
        m.write (rest, 14);
    }
    m.write ("data", 4); m.writeInt ((int) dataSize);
    for (int i = 0; i < a.getNumSamples(); ++i)
        for (int c = 0; c < ch; ++c)
        {
            const float v = a.getSample (c, i);
            if (floatFmt) m.writeFloat (v);
            else          m.writeShort ((short) juce::jlimit (-32768, 32767, (int) (v * 32767.0f)));
        }
    f.replaceWithData (m.getData(), m.getDataSize());
}

std::unique_ptr<BreakCloudProcessor> makeProc()
{
    std::unique_ptr<BreakCloudProcessor> p (dynamic_cast<BreakCloudProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (0, 2, 48000.0, 256);
    p->prepareToPlay (48000.0, 256);
    return p;
}

float paramValue (BreakCloudProcessor& p, const char* id)
{
    auto* prm = p.apvts.getParameter (id);
    return prm->convertFrom0to1 (prm->getValue());
}
} // namespace

int runLoadingTests()
{
    std::printf ("\n--- loading and sessions ---\n");
    int fails = 0;
    auto check = [&] (bool ok, const juce::String& what) { std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; };

    const double sr = 44100.0;
    const auto dir = testDir();
    const auto audio = tone (sr, 2.0, 220.0f);

    // ---- Files ----
    {
        auto p = makeProc();
        auto load = [&] (const juce::File& f) { const bool ok = p->setSlotFile (0, f, true); std::printf ("     -> %s\n", p->loadMessage.toRawUTF8()); return ok; };

        auto normal = dir.getChildFile ("normal.wav");       writeWav (normal, audio, sr, 24);
        check (load (normal) && p->loadMessage.contains ("Loaded"), "normal 24-bit WAV");

        auto unfinished = dir.getChildFile ("1-Audio 0001 [2026-12-02 143012].wav");
        writeRawWav (unfinished, audio, sr, false, 0, 0, false);
        check (load (unfinished), "WAV with data size 0 (Live still writing): loads");
        check (p->loadMessage.contains ("repaired"), "  ... and says the header was repaired");

        auto huge = dir.getChildFile ("huge-size.wav");
        writeRawWav (huge, audio, sr, true, 0xFFFFFFFFu, 0xFFFFFFFFu, true);
        check (load (huge), "32-bit float WAVE_FORMAT_EXTENSIBLE with size 0xFFFFFFFF: loads");

        auto upper = dir.getChildFile ("UPPER.WAV");         writeWav (upper, audio, sr, 16);
        check (load (upper), "upper-case .WAV extension");

        auto asd = dir.getChildFile ("normal.wav.asd");      asd.replaceWithText ("not audio");
        check (load (asd) && p->slotInfo[0].file == normal, ".asd analysis file loads its audio file");

        check (! load (dir.getChildFile ("nope.wav")) && p->loadMessage.contains ("not found"), "missing file: clear error");

        auto junk = dir.getChildFile ("notes.txt");          junk.replaceWithText ("hello");
        check (! load (junk) && p->loadMessage.contains ("not a supported"), "text file: clear error");
    }

    // ---- Folders, text drops, full slots ----
    {
        auto p = makeProc();
        auto folder = dir.getChildFile ("kit");
        folder.createDirectory();
        for (int i = 0; i < 3; ++i) writeWav (folder.getChildFile ("hit" + juce::String (i) + ".wav"), tone (sr, 1.0, 100.0f + 100.0f * i), sr, 16);
        check (p->addSamples ({ folder }) == 3, "a dropped folder loads the 3 audio files inside");

        const auto text = "file://" + juce::URL::addEscapeChars (dir.getChildFile ("normal.wav").getFullPathName(), false, false).replace ("%2F", "/");
        const auto files = BreakCloudProcessor::filesFromText ("\"" + dir.getChildFile ("UPPER.WAV").getFullPathName() + "\"\n" + text);
        check (files.size() == 2 && files[0].existsAsFile() && files[1].existsAsFile(), "text drop: quoted path and file:// URL become files");
        check (p->addSamples (files) == 2, "text-dropped files load");

        juce::Array<juce::File> many;
        for (int i = 0; i < 4; ++i) many.add (dir.getChildFile ("normal.wav"));
        p->addSamples (many);
        check (p->numUsedSlots() == 8 && p->loadMessage.contains ("full"), "9th sample: 'all slots full' message");
    }

    // ---- Session from v0.1: one path in a property, values in PARAM children ----
    {
        auto p = makeProc();
        juce::XmlElement xml ("breakCloud");
        xml.setAttribute ("samplePath", dir.getChildFile ("normal.wav").getFullPathName());
        auto addParam = [&] (const char* id, double v) { auto* e = xml.createNewChildElement ("PARAM"); e->setAttribute ("id", id); e->setAttribute ("value", v); };
        addParam ("amen", 0.75); addParam ("break", 0.2); addParam ("gravity", -0.3); addParam ("beats", 8);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (xml, mb);
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        p->processPendingLoads();
        check (p->slotInfo[0].used(), "v0.1 session: its sample loads into S1");
        check (std::abs (paramValue (*p, "amen") - 0.75f) < 1e-4f && std::abs (paramValue (*p, "gravity") + 0.3f) < 1e-4f,
               "v0.1 session: saved values win over the new defaults (Amen 0.75, Gravity -0.3)");
        check (std::abs (paramValue (*p, "warpPitch")) < 1e-4f, "v0.1 session: parameters it did not have get the defaults");
    }

    // ---- Session from this version: round trip, with a missing file ----
    {
        auto a = makeProc();
        a->setSlotFile (0, dir.getChildFile ("normal.wav"), true);
        a->setSlotFile (2, dir.getChildFile ("UPPER.WAV"), true);
        a->setSlotBeats (2, 8);
        auto set = [&] (const char* id, float v) { auto* prm = a->apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        set ("amen", 0.6f); set ("ph1_x", 0.3f); set ("fxAlgo", 5.0f); set ("mod3_amt", -0.4f);
        a->apvts.getParameter ("smp3_mute")->setValueNotifyingHost (1.0f);

        // Also a slot whose file will be gone
        auto gone = dir.getChildFile ("gone.wav");
        writeWav (gone, audio, sr, 16);
        a->setSlotFile (4, gone, true);

        juce::MemoryBlock mb;
        a->getStateInformation (mb);
        gone.deleteFile();

        auto b = makeProc();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        b->processPendingLoads();

        bool same = true;
        for (auto* prm : a->getParameters())
        {
            auto* ra = dynamic_cast<juce::RangedAudioParameter*> (prm);
            auto* rb = b->apvts.getParameter (ra->getParameterID());
            if (rb == nullptr || std::abs (ra->getValue() - rb->getValue()) > 1e-5f) { same = false; std::printf ("     differs: %s\n", ra->getParameterID().toRawUTF8()); }
        }
        check (same, "round trip: all " + juce::String (a->getParameters().size()) + " parameter values are restored");
        check (b->slotInfo[0].used() && b->slotInfo[2].used() && b->slotBeats[2].load() == 8, "round trip: samples and per-slot beats are restored");
        check (b->slotInfo[4].missing && b->slotInfo[4].file == gone, "a missing file is kept as 'missing' with its path");

        juce::MemoryBlock mb2;
        b->getStateInformation (mb2);
        auto c = makeProc();
        c->setStateInformation (mb2.getData(), (int) mb2.getSize());
        c->processPendingLoads();
        check (c->slotInfo[4].missing && c->slotInfo[4].file == gone, "saving again keeps the missing file's path (relink later)");

        writeWav (gone, audio, sr, 16);
        check (c->setSlotFile (4, gone, true) && c->slotInfo[4].used() && ! c->slotInfo[4].missing, "relink: loading the file into the slot clears 'missing'");
    }

    std::printf ("--- %d loading failures ---\n", fails);
    return fails;
}
