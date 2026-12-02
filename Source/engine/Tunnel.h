#pragma once
// "Tunnel": a tuned feedback comb with a low-pass in the loop.
// It gives a pitched, hollow resonance. Slightly different delay per side for width.

#include <juce_core/juce_core.h>
#include <vector>
#include <cmath>

namespace bc
{
class Tunnel
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (int) juce::nextPowerOfTwo ((int) (sr / 20.0) + 8);
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        w = 0;
        lp[0] = lp[1] = 0.0f;
        delay = (float) (sr / 220.0);
    }

    /** Clears the comb without allocating. */
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        lp[0] = lp[1] = 0.0f;
        wasOn = false;
    }

    void process (float* L, float* R, int n, float amount, float freq, float fb, float damp = 0.4f, float spread = 0.2f)
    {
        if (amount < 1.0e-4f) { wasOn = false; return; }
        if (! wasOn) { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); wasOn = true; }

        const float target = juce::jlimit (2.0f, (float) size - 4.0f, (float) (sr / freq));
        float* io[2] = { L, R };
        const float lpCoef = 0.05f + 0.6f * (1.0f - juce::jlimit (0.0f, 1.0f, damp));
        const float rMul = std::pow (2.0f, -juce::jlimit (0.0f, 1.0f, spread) / 12.0f);   // up to one semitone higher
        for (int s = 0; s < n; ++s)
        {
            delay += (target - delay) * 0.002f;
            for (int c = 0; c < 2; ++c)
            {
                const float x = io[c][s];
                const float d = readFrac (c, c == 0 ? delay : delay * rMul);
                lp[c] += (d - lp[c]) * lpCoef;
                const float y = x + fb * lp[c];
                buf[(size_t) c][(size_t) w] = std::tanh (y);
                io[c][s] = x * (1.0f - amount) + y * amount * (1.0f - 0.5f * fb);
            }
            w = (w + 1) & mask;
        }
    }

private:
    float readFrac (int c, float d) const
    {
        const float rp = (float) w - d;
        const int i0 = (int) std::floor (rp);
        const float f = rp - (float) i0;
        const float a = buf[(size_t) c][(size_t) (i0 & mask)];
        const float b = buf[(size_t) c][(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * f;
    }

    double sr = 44100.0;
    std::vector<float> buf[2];
    int size = 4096, mask = 4095, w = 0;
    float lp[2] {};
    float delay = 200.0f;
    bool wasOn = false;
};
} // namespace bc
