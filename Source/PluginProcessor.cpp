#include "PluginProcessor.h"
#include "PluginEditor.h"

BreakCloudProcessor::BreakCloudProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "breakCloud", bc::createLayout())
{
    formats.registerBasicFormats();
    for (auto& b : slotBeats) b.store (16);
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
    engine.prepare (sampleRate, samplesPerBlock, apvts, vis, slotBeats, auditionRequest);
}

void BreakCloudProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    bc::HostTime ht;
    if (auto* host = getPlayHead())
    {
        if (auto pos = host->getPosition())
        {
            if (auto bpm = pos->getBpm())         { ht.hasBpm = true; ht.bpm = *bpm; }
            if (auto ppq = pos->getPpqPosition()) { ht.hasPpq = true; ht.ppq = *ppq; }
            ht.playing = pos->getIsPlaying();
        }
    }

    engine.process (buffer, midi, current.load (std::memory_order_acquire), ht);
}

//==============================================================================
bool BreakCloudProcessor::setSlotFile (int slot, const juce::File& file, bool guessBeats)
{
    if (slot < 0 || slot >= bc::kNumSamples) return false;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return false;

    const auto maxLen = (juce::int64) (reader->sampleRate * 60.0); // 60 s limit
    const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
    const int nch = (int) juce::jlimit (1u, 2u, reader->numChannels);

    juce::AudioBuffer<float> audio (nch, len);
    reader->read (&audio, 0, len, 0, true, nch > 1);

    auto sd = bc::analyseSample (std::move (audio), reader->sampleRate, file.getFileNameWithoutExtension());
    if (sd->length() <= 1024 || sd->basePoints.empty())
        return false;
    sd->file = file;

    // UI copies
    auto& info = slotInfo[(size_t) slot];
    constexpr int bins = 600;
    info.peaks.assign (bins, 0.0f);
    for (int c = 0; c < sd->audio.getNumChannels(); ++c)
    {
        const float* d = sd->audio.getReadPointer (c);
        for (int i = 0; i < sd->length(); ++i)
        {
            auto& pk = info.peaks[(size_t) ((juce::int64) i * bins / sd->length())];
            pk = juce::jmax (pk, std::abs (d[i]));
        }
    }
    info.onsetsNorm.clear();
    for (auto o : sd->onsets)
        info.onsetsNorm.push_back ((float) o / (float) sd->length());
    info.name = sd->name;
    info.file = file;

    if (guessBeats)
        slotBeats[(size_t) slot].store (sd->guessedBeats);

    slotData[(size_t) slot] = std::move (sd);
    rebuildSet();
    return true;
}

int BreakCloudProcessor::addSamples (const juce::Array<juce::File>& files)
{
    int loaded = 0;
    int slot = 0;
    for (auto& f : files)
    {
        while (slot < bc::kNumSamples && slotData[(size_t) slot] != nullptr) ++slot;
        if (slot >= bc::kNumSamples) break;
        if (setSlotFile (slot, f, true)) ++loaded;
    }
    return loaded;
}

void BreakCloudProcessor::clearSlot (int slot)
{
    if (slot < 0 || slot >= bc::kNumSamples) return;
    slotData[(size_t) slot] = nullptr;
    slotInfo[(size_t) slot] = {};
    rebuildSet();
}

void BreakCloudProcessor::setSlotBeats (int slot, int beats)
{
    if (slot >= 0 && slot < bc::kNumSamples)
        slotBeats[(size_t) slot].store (juce::jlimit (1, 64, beats));
}

int BreakCloudProcessor::numUsedSlots() const
{
    int n = 0;
    for (auto& s : slotData) if (s != nullptr) ++n;
    return n;
}

void BreakCloudProcessor::rebuildSet()
{
    auto set = std::make_unique<bc::SampleSet>();
    set->slots = slotData;
    set->buildCloud();

    for (int i = 0; i < bc::kNumSamples; ++i)
    {
        auto& info = slotInfo[(size_t) i];
        const auto* sd = set->get (i);
        info.cloudPoints = (int) set->bySample[(size_t) i].size();
        info.seconds = sd != nullptr ? sd->length() / sd->sampleRate : 0.0;
        info.msPerPoint = info.cloudPoints > 0 ? info.seconds * 1000.0 / info.cloudPoints : 0.0;
    }

    // Hand over to the audio thread. Keep the old set alive for a while:
    // the audio thread may still read it during the current block.
    current.store (set.get(), std::memory_order_release);
    if (owned != nullptr)
        graveyard.push_back ({ std::move (owned), juce::Time::getMillisecondCounter() });
    owned = std::move (set);
    ++sampleVersion;
}

void BreakCloudProcessor::timerCallback()
{
    std::vector<PendingSlot> todo;
    {
        const juce::ScopedLock sl (pendingLock);
        std::swap (todo, pending);
    }
    for (auto& p : todo)
    {
        if (p.file.existsAsFile() && setSlotFile (p.slot, p.file, false))
            setSlotBeats (p.slot, p.beats);
    }

    const auto now = juce::Time::getMillisecondCounter();
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [now] (const Retired& r) { return now - r.time > 2000; }),
                     graveyard.end());
}

//==============================================================================
bool BreakCloudProcessor::getPointInfo (int index, PointInfo& out) const
{
    // Only immutable fields are read; the audio thread changes positions, not these.
    if (owned == nullptr || index < 0 || index >= (int) owned->points.size()) return false;
    const auto& pt = owned->points[(size_t) index];
    const auto* sd = owned->get (pt.sample);
    out.slot = pt.sample;
    out.slice = pt.slice;
    out.startSec = sd != nullptr ? pt.start / sd->sampleRate : 0.0;
    out.hx = pt.hx; out.hy = pt.hy; out.hz = pt.hz;
    return true;
}

//==============================================================================
void BreakCloudProcessor::resetParam (juce::RangedAudioParameter* p)
{
    if (p == nullptr) return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}

void BreakCloudProcessor::resetGroup (const juce::String& group)
{
    for (auto* param : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (bc::paramMeta (r->getParameterID()).group == group)
                resetParam (r);
}

void BreakCloudProcessor::resetAll()
{
    for (auto* param : getParameters())
        resetParam (dynamic_cast<juce::RangedAudioParameter*> (param));
}

//==============================================================================
void BreakCloudProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLES"), nullptr);

    juce::ValueTree samples ("SAMPLES");
    for (int i = 0; i < bc::kNumSamples; ++i)
    {
        if (! slotInfo[(size_t) i].used()) continue;
        juce::ValueTree s ("SLOT");
        s.setProperty ("index", i, nullptr);
        s.setProperty ("path", slotInfo[(size_t) i].file.getFullPathName(), nullptr);
        s.setProperty ("beats", slotBeats[(size_t) i].load(), nullptr);
        samples.appendChild (s, nullptr);
    }
    state.appendChild (samples, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BreakCloudProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    std::vector<PendingSlot> toLoad;

    auto samples = state.getChildWithName ("SAMPLES");
    for (auto s : samples)
        toLoad.push_back ({ (int) s.getProperty ("index"), juce::File (s.getProperty ("path").toString()),
                            (int) s.getProperty ("beats", 16) });
    state.removeChild (samples, nullptr);

    // v0.1 sessions stored one path in a property
    const juce::String oldPath = state.getProperty ("samplePath").toString();
    if (oldPath.isNotEmpty() && toLoad.empty())
        toLoad.push_back ({ 0, juce::File (oldPath), 16 });

    apvts.replaceState (state);

    const juce::ScopedLock sl (pendingLock);
    pending = std::move (toLoad);   // loaded on the message thread by the timer
}

juce::AudioProcessorEditor* BreakCloudProcessor::createEditor()
{
    return new BreakCloudEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BreakCloudProcessor();
}
