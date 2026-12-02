#pragma once
// Built-in effects. The engine runs them in this order on each 32-sample chunk:
//   Filter -> Drive -> Crush -> (Tunnel) -> Delay -> Reverb
// All values come from the mod matrix, so every effect control can be modulated.

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <cmath>

namespace bc
{
//==============================================================================
/** Stereo state-variable filter (TPT / Zavalishin). type: 0 off, 1 LP, 2 BP, 3 HP. */
class SvFilter
{
public:
    void prepare (double sampleRate) { sr = sampleRate; ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; cut = 20000.0f; }

    void process (float* L, float* R, int n, int type, float cutoffHz, float res)
    {
        if (type == 0) { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; return; }

        const float target = juce::jlimit (20.0f, (float) (sr * 0.45), cutoffHz);
        const float k = 2.0f - 1.96f * juce::jlimit (0.0f, 1.0f, res);   // damping: 2 = flat, ~0 = self-oscillation
        float* io[2] = { L, R };

        for (int s = 0; s < n; ++s)
        {
            cut += (target - cut) * 0.02f;
            const float g = std::tan (juce::MathConstants<float>::pi * cut / (float) sr);
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1, a3 = g * a2;

            for (int c = 0; c < 2; ++c)
            {
                const float v0 = io[c][s];
                const float v3 = v0 - ic2[c];
                const float v1 = a1 * ic1[c] + a2 * v3;
                const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2.0f * v1 - ic1[c];
                ic2[c] = 2.0f * v2 - ic2[c];
                io[c][s] = type == 1 ? v2 : (type == 2 ? v1 * k : v0 - k * v1 - v2);
            }
        }
    }

private:
    double sr = 44100.0;
    float ic1[2] {}, ic2[2] {};
    float cut = 20000.0f;
};

//==============================================================================
/** Overdrive (tanh with level compensation and a tone low-pass) and bit/rate crusher. */
class DriveCrush
{
public:
    void prepare (double sampleRate) { sr = sampleRate; lp[0] = lp[1] = 0.0f; hold[0] = hold[1] = 0.0f; holdCount = 0.0f; }

    void process (float* L, float* R, int n, float drive, float tone, float bits, float rate)
    {
        float* io[2] = { L, R };

        if (drive > 0.001f)
        {
            const float gain = std::pow (40.0f, drive);               // 1x .. 40x
            const float comp = 1.0f / std::tanh (juce::jmin (gain, 3.0f));
            const float fc = 800.0f * std::pow (20.0f, tone);          // 800 Hz .. 16 kHz
            const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr);
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < n; ++s)
                {
                    const float y = std::tanh (io[c][s] * gain) * comp;
                    lp[c] += (y - lp[c]) * a;
                    io[c][s] = lp[c];
                }
        }

        const bool crushBits = bits < 15.9f;
        const bool crushRate = rate > 0.001f;
        if (! crushBits && ! crushRate) return;

        const float step = std::pow (2.0f, 1.0f - bits);               // quantisation step for a -1..1 signal
        const float holdLen = 1.0f + rate * rate * 63.0f;               // hold each sample 1..64 times
        for (int s = 0; s < n; ++s)
        {
            holdCount -= 1.0f;
            if (holdCount <= 0.0f || ! crushRate)
            {
                holdCount += holdLen;
                for (int c = 0; c < 2; ++c)
                {
                    float v = io[c][s];
                    if (crushBits) v = std::round (v / step) * step;
                    hold[c] = v;
                }
            }
            for (int c = 0; c < 2; ++c) io[c][s] = hold[c];
        }
    }

private:
    double sr = 44100.0;
    float lp[2] {}, hold[2] {};
    float holdCount = 0.0f;
};

//==============================================================================
/** Tempo-synced stereo delay with ping-pong width and a darkening feedback path. */
class SyncDelay
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = (int) juce::nextPowerOfTwo ((int) (sr * 8.0));   // 8 s: one bar at 30 bpm
        mask = size - 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        w = 0; lp[0] = lp[1] = 0.0f;
        delay = (float) (sr * 0.25);
    }

    void process (float* L, float* R, int n, float mix, float beats, double bpm, float fb, float tone, float width)
    {
        if (mix < 1.0e-4f && ! active) return;
        active = mix >= 1.0e-4f;

        const float target = juce::jlimit (16.0f, (float) size - 4.0f, (float) (beats * 60.0 / juce::jmax (20.0, bpm) * sr));
        const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (500.0f * std::pow (32.0f, tone)) / (float) sr);
        const float cross = juce::jlimit (0.0f, 1.0f, width);

        for (int s = 0; s < n; ++s)
        {
            delay += (target - delay) * 0.0005f;     // slow glide, so tempo changes do not click
            const float dl = read (0, delay), dr = read (1, delay);
            lp[0] += (dl - lp[0]) * a;
            lp[1] += (dr - lp[1]) * a;

            const float inL = L[s], inR = R[s];
            // Ping-pong: with full width, each side feeds the other side, and the input enters on the left only
            const float monoIn = 0.5f * (inL + inR);
            const float feedL = (1.0f - cross) * (inL + fb * lp[0]) + cross * (monoIn + fb * lp[1]);
            const float feedR = (1.0f - cross) * (inR + fb * lp[1]) + cross * (fb * lp[0]);
            buf[0][(size_t) w] = std::tanh (feedL);
            buf[1][(size_t) w] = std::tanh (feedR);
            w = (w + 1) & mask;

            L[s] = inL + mix * dl;
            R[s] = inR + mix * dr;
        }
    }

private:
    float read (int c, float d) const
    {
        const float rp = (float) w - d;
        const int i0 = (int) std::floor (rp);
        const float f = rp - (float) i0;
        const float x0 = buf[c][(size_t) (i0 & mask)], x1 = buf[c][(size_t) ((i0 + 1) & mask)];
        return x0 + (x1 - x0) * f;
    }

    double sr = 44100.0;
    std::vector<float> buf[2];
    int size = 0, mask = 0, w = 0;
    float lp[2] {};
    float delay = 1000.0f;
    bool active = false;
};

//==============================================================================
/** Reverb: JUCE's Freeverb-style reverb with wet/dry mix. */
class SpaceReverb
{
public:
    void prepare (double sampleRate) { reverb.setSampleRate (sampleRate); reverb.reset(); }

    void process (float* L, float* R, int n, float mix, float size, float damp, float width)
    {
        if (mix < 1.0e-4f)
        {
            if (active) { reverb.reset(); active = false; }
            return;
        }
        active = true;

        juce::Reverb::Parameters p;
        p.roomSize = size;
        p.damping = damp;
        p.width = width;
        // juce::Reverb scales dry by 2 and wet by 3 inside; undo that so Mix = 1 is not louder than the input
        p.wetLevel = mix / 3.0f;
        p.dryLevel = (1.0f - 0.5f * mix) / 2.0f;
        p.freezeMode = 0.0f;
        reverb.setParameters (p);
        reverb.processStereo (L, R, n);
    }

private:
    juce::Reverb reverb;
    bool active = false;
};
} // namespace bc
