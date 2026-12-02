#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <memory>
#include <array>
#include "Params.h"

namespace bc
{
/** One point in the cloud = one short grain of one sample.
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
    int sample = 0;                 // sample pool slot (0..7)
};

/** One analysed sample. Immutable after analysis, shared between sample sets. */
struct SampleData
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100.0;
    juce::String name;
    juce::File file;
    std::vector<int> onsets;            // always starts with 0
    std::vector<CloudPoint> basePoints; // home positions only
    int guessedBeats = 16;

    int length() const { return audio.getNumSamples(); }

    int sliceOf (int pos) const
    {
        auto it = std::upper_bound (onsets.begin(), onsets.end(), pos);
        return juce::jmax (0, (int) std::distance (onsets.begin(), it) - 1);
    }
};

using SamplePtr = std::shared_ptr<const SampleData>;

/** The sample pool as the audio thread sees it: up to 8 slots and one combined cloud.
    The message thread builds a new set on each change and swaps it in. */
struct SampleSet
{
    std::array<SamplePtr, kNumSamples> slots {};
    std::vector<CloudPoint> points;   // mutable: the audio thread runs physics on them
    std::array<std::vector<int>, kNumSamples> bySample;   // point indices per slot, sorted by start

    /** The point whose grain contains this position of a slot's sample (or -1). */
    int pointAt (int slot, double pos) const
    {
        if (slot < 0 || slot >= kNumSamples) return -1;
        const auto& list = bySample[(size_t) slot];
        if (list.empty()) return -1;
        // Last point with start <= pos
        int lo = 0, hi = (int) list.size() - 1;
        if (pos < points[(size_t) list[0]].start) return list[0];
        while (lo < hi)
        {
            const int mid = (lo + hi + 1) / 2;
            if (points[(size_t) list[(size_t) mid]].start <= pos) lo = mid; else hi = mid - 1;
        }
        return list[(size_t) lo];
    }

    const SampleData* get (int slot) const
    {
        return (slot >= 0 && slot < kNumSamples) ? slots[(size_t) slot].get() : nullptr;
    }

    int firstUsed() const
    {
        for (int i = 0; i < kNumSamples; ++i)
            if (slots[(size_t) i] != nullptr) return i;
        return -1;
    }

    bool contains (const SampleData* sd) const
    {
        for (auto& s : slots)
            if (s.get() == sd) return true;
        return false;
    }

    /** Builds the combined cloud. Each sample gets an equal share of kMaxCloud points. */
    void buildCloud()
    {
        points.clear();
        for (auto& b : bySample) b.clear();
        int used = 0;
        for (auto& s : slots) if (s != nullptr) ++used;
        if (used == 0) return;

        const int share = kMaxCloud / used;
        for (int i = 0; i < kNumSamples; ++i)
        {
            const auto& s = slots[(size_t) i];
            if (s == nullptr || s->basePoints.empty()) continue;
            const int n = (int) s->basePoints.size();
            const double step = juce::jmax (1.0, (double) n / share);
            for (double k = 0; k < n; k += step)
            {
                auto p = s->basePoints[(size_t) k];
                p.sample = i;
                bySample[(size_t) i].push_back ((int) points.size());
                points.push_back (p);
            }
        }
    }
};

/** Detects onsets, builds the base points and guesses the beat count. Runs on the message thread. */
std::shared_ptr<SampleData> analyseSample (juce::AudioBuffer<float>&& audio, double sampleRate, const juce::String& name);
} // namespace bc
