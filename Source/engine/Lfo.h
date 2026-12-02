#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

namespace bc
{
class Lfo
{
public:
    enum Shape { Sine, Triangle, Saw, Square, SampleHold, Smooth };

    void advance (double dt, double hz) { setPhase (phase + dt * hz); }

    /** Set an absolute phase (used for tempo sync). Detects wraps for S&H. */
    void setPhase (double p)
    {
        p -= std::floor (p);
        if (p < phase)
        {
            prevHeld = held;
            held = rng.nextFloat() * 2.0f - 1.0f;
        }
        phase = p;
    }

    /** Bipolar output -1..1 */
    float value (int shape) const
    {
        const auto p = (float) phase;
        switch (shape)
        {
            case Sine:       return std::sin (juce::MathConstants<float>::twoPi * p);
            case Triangle:   return 4.0f * std::abs (p - 0.5f) - 1.0f;
            case Saw:        return 2.0f * p - 1.0f;
            case Square:     return p < 0.5f ? 1.0f : -1.0f;
            case SampleHold: return held;
            case Smooth:
            {
                const float t = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * p);
                return prevHeld + (held - prevHeld) * t;
            }
            default: return 0.0f;
        }
    }

    double phase = 0.0;

private:
    float held = 0.0f, prevHeld = 0.0f;
    juce::Random rng;
};
} // namespace bc
