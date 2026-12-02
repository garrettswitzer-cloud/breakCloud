#include "PluginProcessor.h"
#include "PluginEditor.h"

BreakCloudProcessor::BreakCloudProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "breakCloud", bc::createLayout())
{
    formats.registerBasicFormats();
    startTimer (100);
}

BreakCloudProcessor::~BreakCloudProcessor()
{
    stopTimer();
    current.store (nullptr);
}

bool BreakCloudProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void BreakCloudProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, apvts, vis);
}

void BreakCloudProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    bc::HostTime ht;
    if (auto* host = getPlayHead())
    {
        if (auto pos = host->getPosition())
        {
            if (auto bpm = pos->getBpm())        { ht.hasBpm = true; ht.bpm = *bpm; }
            if (auto ppq = pos->getPpqPosition()) { ht.hasPpq = true; ht.ppq = *ppq; }
            ht.playing = pos->getIsPlaying();
        }
    }

    engine.process (buffer, midi, current.load (std::memory_order_acquire), ht);
}

//==============================================================================
bool BreakCloudProcessor::loadSample (const juce::File& file, bool guessBeats)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return false;

    const auto maxLen = (juce::int64) (reader->sampleRate * 60.0); // 60 s limit
    const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
    const int nch = (int) juce::jlimit (1u, 2u, reader->numChannels);

    juce::AudioBuffer<float> audio (nch, len);
    reader->read (&audio, 0, len, 0, true, nch > 1);

    auto sd = bc::analyseSample (std::move (audio), reader->sampleRate, file.getFileNameWithoutExtension());
    if (sd->length() <= 1024)
        return false;

    // UI copies
    constexpr int bins = 600;
    peaks.assign (bins, 0.0f);
    for (int c = 0; c < sd->audio.getNumChannels(); ++c)
    {
        const float* d = sd->audio.getReadPointer (c);
        for (int i = 0; i < sd->length(); ++i)
        {
            auto& pk = peaks[(size_t) ((juce::int64) i * bins / sd->length())];
            pk = juce::jmax (pk, std::abs (d[i]));
        }
    }
    onsetsNorm.clear();
    for (auto o : sd->onsets)
        onsetsNorm.push_back ((float) o / (float) sd->length());
    sampleName = sd->name;

    if (guessBeats)
    {
        // Assume 4/4 and pick the beat count that gives a tempo between 90 and 180 bpm
        const double secs = sd->length() / sd->sampleRate;
        int b = 4;
        while (b < 64 && b * 60.0 / secs < 90.0) b *= 2;
        if (auto* p = apvts.getParameter ("beats"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) b));
            p->endChangeGesture();
        }
    }

    // Hand over to the audio thread. Keep the old one alive for a while.
    current.store (sd.get(), std::memory_order_release);
    if (owned != nullptr)
        graveyard.push_back ({ std::move (owned), juce::Time::getMillisecondCounter() });
    owned = std::move (sd);

    samplePath = file;
    ++sampleVersion;
    return true;
}

void BreakCloudProcessor::timerCallback()
{
    juce::File f;
    {
        const juce::ScopedLock sl (pendingLock);
        std::swap (f, pendingLoad);
    }
    if (f.existsAsFile())
        loadSample (f, false);

    const auto now = juce::Time::getMillisecondCounter();
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [now] (const Retired& r) { return now - r.time > 2000; }),
                     graveyard.end());
}

//==============================================================================
void BreakCloudProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("samplePath", samplePath.getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BreakCloudProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            const juce::String path = state.getProperty ("samplePath").toString();
            apvts.replaceState (state);
            if (path.isNotEmpty())
            {
                const juce::ScopedLock sl (pendingLock);
                pendingLoad = juce::File (path); // loaded on the message thread by the timer
            }
        }
    }
}

juce::AudioProcessorEditor* BreakCloudProcessor::createEditor()
{
    return new BreakCloudEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BreakCloudProcessor();
}
