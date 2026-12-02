#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "engine/BreakEngine.h"
#include "engine/AudioFileReading.h"

class BreakCloudProcessor : public juce::AudioProcessor,
                            private juce::Timer
{
public:
    BreakCloudProcessor();
    ~BreakCloudProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "breakCloud"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // Sample pool (message thread only)
    /** Loads files into the free slots, in order. Folders load the audio files inside them.
        Returns how many loaded. The result text is in loadMessage. */
    int addSamples (const juce::Array<juce::File>& files);
    /** Turns dropped text (paths, file:// URLs, one per line) into files. */
    static juce::Array<juce::File> filesFromText (const juce::String& text);
    /** Loads one file into one slot (replaces what is there). */
    bool setSlotFile (int slot, const juce::File& file, bool guessBeats = true);
    void clearSlot (int slot);
    void setSlotBeats (int slot, int beats);
    int numUsedSlots() const;

    struct SlotInfo
    {
        juce::String name;
        juce::File file;
        std::vector<float> peaks;      // 0..1 per bin
        std::vector<float> onsetsNorm; // 0..1
        bool missing = false;          // restored from a session, but the file was not found or not readable
        int cloudPoints = 0;           // points this sample has in the shared cloud
        double seconds = 0.0;
        double msPerPoint = 0.0;       // spacing between grain starts
        bool used() const { return name.isNotEmpty() && ! missing; }
    };
    std::array<SlotInfo, bc::kNumSamples> slotInfo;
    bc::SlotBeats slotBeats;
    int sampleVersion = 0;

    //==========================================================================
    // Load status for the UI (message thread)
    juce::String loadMessage;
    bool loadMessageIsError = false;
    int loadMessageVersion = 0;
    static juce::File logFile();

    /** The point of a slot's sample at a position (0..1), for click-to-hear in the sample view. */
    int pointAtPosition (int slot, double norm) const;

    // Point inspector (message thread)
    struct PointInfo { int slot = -1, slice = 0; double startSec = 0.0; float hx = 0, hy = 0, hz = 0; };
    bool getPointInfo (int index, PointInfo& out) const;
    /** Plays one point's grain once, at its own pitch. */
    void auditionPoint (int index) { auditionRequest.store (index); }

    //==========================================================================
    // Resets (message thread)
    void resetGroup (const juce::String& group);   // e.g. "physics", "ph2", "matrix"

    /** Loads the samples of a restored session now (the timer also does this every 100 ms). */
    void processPendingLoads();
    void resetAll();

    juce::AudioProcessorValueTreeState apvts;
    bc::VisualState vis;

private:
    void timerCallback() override;
    void rebuildSet();
    void resetParam (juce::RangedAudioParameter* p);
    void setLoadMessage (const juce::String& text, bool isError);

    bc::BreakEngine engine;
    juce::AudioFormatManager formats;

    std::array<bc::SamplePtr, bc::kNumSamples> slotData {};
    std::atomic<bc::SampleSet*> current { nullptr };
    std::unique_ptr<bc::SampleSet> owned;
    struct Retired { std::unique_ptr<bc::SampleSet> set; juce::uint32 time; };
    std::vector<Retired> graveyard;

    std::atomic<int> auditionRequest { -1 };

    struct PendingSlot { int slot; juce::File file; int beats; };
    std::vector<PendingSlot> pending;
    juce::CriticalSection pendingLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreakCloudProcessor)
};
