#pragma once
// Lock-free bridge from the audio thread to the UI.
// The audio thread writes with relaxed atomics; the UI reads at 60 fps.
// Tearing between points is acceptable for visuals.

#include "Params.h"
#include <array>
#include <atomic>

namespace bc
{
struct VisualState
{
    static constexpr int probeFields = 6; // x, y, catch radius, level, candidate point (-1 = none), unused

    VisualState()
    {
        for (auto& a : pts)     a.store (0.0f);
        for (auto& a : probes)  a.store (0.0f);
        for (auto& a : heads)   a.store (-1.0f);
        for (auto& a : sources) a.store (0.0f);
    }

    std::array<std::atomic<float>, kMaxPoints * 4> pts;                 // x, y, z, glow
    std::atomic<int> numPoints { 0 };
    std::array<std::atomic<float>, kNumPlayheads * probeFields> probes;
    std::array<std::atomic<float>, kNumPlayheads> heads;                // 0..1 in the sample, -1 = idle
    std::array<std::atomic<float>, NumSources> sources;
    std::atomic<float> attractX { 0.5f }, attractY { 0.5f }, attract { 0.0f };
};
} // namespace bc
