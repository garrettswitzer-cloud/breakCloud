#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "engine/BreakEngine.h"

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
    /** Loads files into the free slots, in order. Returns how many loaded. */
    int addSamples (const juce::Array<juce::File>& files);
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
        int cloudPoints = 0;           // points this sample has in the shared cloud
        double seconds = 0.0;
        double msPerPoint = 0.0;       // spacing between grain starts
        bool used() const { return name.isNotEmpty(); }
    };
    std::array<SlotInfo, bc::kNumSamples> slotInfo;
    bc::SlotBeats slotBeats;
    int sampleVersion = 0;

    //==========================================================================
    // Point inspector (message thread)
    struct PointInfo { int slot = -1, slice = 0; double startSec = 0.0; float hx = 0, hy = 0, hz = 0; };
    bool getPointInfo (int index, PointInfo& out) const;
    /** Plays one point's grain once, at its own pitch. */
    void auditionPoint (int index) { auditionRequest.store (index); }

    //==========================================================================
    // Resets (message thread)
    void resetGroup (const juce::String& group);   // e.g. "physics", "ph2", "matrix"
    void resetAll();

    juce::AudioProcessorValueTreeState apvts;
    bc::VisualState vis;

private:
    void timerCallback() override;
    void rebuildSet();
    void resetParam (juce::RangedAudioParameter* p);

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
