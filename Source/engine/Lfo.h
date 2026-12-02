#pragma once
#include <juce_core/juce_core.h>
#include <cmath>

namespace bc
{
class Lfo
{
public:
    enum Shape { Sine, Triangle, Saw, Square, SampleHold, Smooth };

    /** Free-running. Returns true when a new cycle starts. */
    bool advance (double dt, double hz, bool randomHold = true) { return setPhase (phase + dt * hz, randomHold); }

    /** Set an absolute phase (used for tempo sync). Returns true when a new cycle starts.
        With randomHold, a new cycle holds a random value. Without it, the caller calls hold(). */
    bool setPhase (double p, bool randomHold = true)
    {
        p -= std::floor (p);
        const bool wrapped = p < phase;
        if (wrapped && randomHold)
            hold (rng.nextFloat() * 2.0f - 1.0f);
        phase = p;
        return wrapped;
    }

    /** Replace the held value of this cycle (bipolar -1..1). Used for cloud-driven S&H. */
    void hold (float v)
    {
        prevHeld = held;
        held = juce::jlimit (-1.0f, 1.0f, v);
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

    float heldValue() const { return held; }

private:
    float held = 0.0f, prevHeld = 0.0f;
    juce::Random rng;
};
} // namespace bc
