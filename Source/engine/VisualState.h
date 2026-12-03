#pragma once
// Lock-free bridge from the audio thread to the UI.
// The audio thread writes with relaxed atomics; the UI reads at 30-60 fps.
// Tearing between values is acceptable for visuals.

#include "Params.h"
#include <array>
#include <atomic>

namespace bc
{
struct VisualState
{
    static constexpr int pointFields = 6;  // x, y, z, glow, sample slot, inside the trim (1 / 0)
    static constexpr int probeFields = 7;  // x, y, catch radius, level, nearest candidate (-1 = none), candidate count, z

    VisualState()
    {
        for (auto& a : pts)       a.store (0.0f);
        for (auto& a : probes)    a.store (0.0f);
        for (auto& a : heads)     a.store (-1.0f);
        for (auto& a : headSlot)  a.store (-1);
        for (auto& a : playPt)    a.store (-1);
        for (auto& a : sources)   a.store (0.0f);
        for (auto& a : modNorm)   a.store (-1.0f);
        for (auto& a : slotAudible) a.store (1);
        for (auto& a : headAudible) a.store (1);
    }

    std::array<std::atomic<float>, kMaxCloud * pointFields> pts;
    std::atomic<int> numPoints { 0 };
    std::array<std::atomic<float>, kNumPlayheads * probeFields> probes;

    // Per playhead, per voice: position 0..1 in its sample (-1 = idle), and the sample slot
    std::array<std::atomic<float>, kNumPlayheads * kMaxVoices> heads;
    std::array<std::atomic<int>,   kNumPlayheads * kMaxVoices> headSlot;
    // Per playhead, per voice: the cloud point that is sounding now (-1 = none)
    std::array<std::atomic<int>,   kNumPlayheads * kMaxVoices> playPt;

    std::array<std::atomic<float>, NumSources> sources;

    // Modulated value of each destination, normalised 0..1 (-1 = not written yet)
    std::array<std::atomic<float>, kMaxDests> modNorm;

    std::atomic<float> attractX { 0.5f }, attractY { 0.5f }, attract { 0.0f };
    std::atomic<double> beat { 0.0 };
    std::array<std::atomic<int>, kNumSamples> slotAudible;     // 1 = heard (solo / mute), 0 = silent
    std::array<std::atomic<int>, kNumPlayheads> headAudible;
    std::atomic<int> fxAlgo { 0 };                             // routing in use now
    std::atomic<int> activeRoutes { 0 };                       // effect routes running (sample + switch combinations)
    std::atomic<int> routeOverflow { 0 };                      // 1 = more combinations than routes (some share)
    std::atomic<int> auditionPt { -1 };                        // point being auditioned
};
} // namespace bc
