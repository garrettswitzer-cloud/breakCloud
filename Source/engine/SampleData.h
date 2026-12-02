#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <memory>

namespace bc
{
/** One point in the cloud = one short grain of the sample.
    Home position comes from audio features:
      x = time in the sample, y = brightness (spectral centroid), z = loudness.
    The physics world moves (x, y, z) away from home. The probes then catch
    points by position, so physics re-maps space to sound. */
struct CloudPoint
{
    float hx = 0, hy = 0, hz = 0;   // home (feature space)
    float x = 0, y = 0, z = 0;      // current position
    float vx = 0, vy = 0, vz = 0;   // velocity
    float glow = 0;                 // visual excitation, 0..1
    float loud = 0;                 // 0..1
    int start = 0;                  // sample start of this grain
    int slice = 0;                  // onset slice this grain belongs to
};

struct SampleData
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100.0;
    juce::String name;
    std::vector<int> onsets;          // always starts with 0
    std::vector<CloudPoint> points;   // audio thread owns the mutable fields

    int length() const { return audio.getNumSamples(); }

    int sliceOf (int pos) const
    {
        auto it = std::upper_bound (onsets.begin(), onsets.end(), pos);
        return juce::jmax (0, (int) std::distance (onsets.begin(), it) - 1);
    }
};

/** Detects onsets and builds the point cloud. Runs on the message thread. */
std::unique_ptr<SampleData> analyseSample (juce::AudioBuffer<float>&& audio, double sampleRate, const juce::String& name);
} // namespace bc
