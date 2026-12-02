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

    /** Message thread only. */
    bool loadSample (const juce::File& file, bool guessBeats);

    juce::AudioProcessorValueTreeState apvts;
    bc::VisualState vis;

    // Message-thread copies for the UI
    std::vector<float> peaks;        // 0..1 per bin
    std::vector<float> onsetsNorm;   // 0..1
    juce::String sampleName;
    int sampleVersion = 0;

private:
    void timerCallback() override;

    bc::BreakEngine engine;
    juce::AudioFormatManager formats;

    std::atomic<bc::SampleData*> current { nullptr };
    std::unique_ptr<bc::SampleData> owned;
    struct Retired { std::unique_ptr<bc::SampleData> data; juce::uint32 time; };
    std::vector<Retired> graveyard;

    juce::File samplePath;
    juce::File pendingLoad;
    juce::CriticalSection pendingLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreakCloudProcessor)
};
