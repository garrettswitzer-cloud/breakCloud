#pragma once
// One playhead = a small pool of "taps". A retrigger starts a new tap and
// fades the old one out over a few ms, so retriggers have no clicks.

#include "SampleData.h"
#include <array>
#include <climits>

namespace bc
{
class Playhead
{
public:
    void prepare (double sr) { xfade = juce::jmax (1, (int) (0.004 * sr)); for (auto& t : taps) t = {}; }

    void trigger (double pos, double rate, int gateSamples, double loopLen)
    {
        fadeOut (taps[(size_t) cur]);

        // Pick a free tap, or steal the quietest one
        int pick = -1;
        float quietest = 2.0f;
        for (int i = 0; i < (int) taps.size(); ++i)
        {
            if (i == cur) continue;
            if (! taps[(size_t) i].active) { pick = i; break; }
            if (taps[(size_t) i].gain < quietest) { quietest = taps[(size_t) i].gain; pick = i; }
        }
        cur = pick;

        Tap& t = taps[(size_t) cur];
        t = {};
        t.active = true;
        t.pos = pos;
        t.rate = rate;
        t.gain = 0.0f;
        t.step = 1.0f / (float) xfade;
        t.gate = gateSamples;
        t.loopStart = pos;
        t.loopLen = loopLen;
    }

    void stop() { for (auto& t : taps) fadeOut (t); }

    bool isActive() const { for (auto& t : taps) if (t.active) return true; return false; }

    /** Position of the newest tap, in samples (or -1). */
    double position() const { return taps[(size_t) cur].active ? taps[(size_t) cur].pos : -1.0; }

    void render (const SampleData& sd, float* L, float* R, int n, float gL, float gR, float rateMul)
    {
        const int len = sd.length();
        if (len <= 1) return;

        for (int s = 0; s < n; ++s)
        {
            float l = 0.0f, r = 0.0f;
            bool needLoop = false;

            for (int i = 0; i < (int) taps.size(); ++i)
            {
                Tap& t = taps[(size_t) i];
                if (! t.active) continue;

                l += read (sd, 0, t.pos, len) * t.gain;
                r += read (sd, 1, t.pos, len) * t.gain;

                const double inc = t.rate * rateMul;
                t.pos += inc;
                while (t.pos >= len) t.pos -= len;
                while (t.pos < 0)    t.pos += len;

                t.gain += t.step;
                if (t.step > 0 && t.gain >= 1.0f) { t.gain = 1.0f; t.step = 0.0f; }
                if (t.step < 0 && t.gain <= 0.0f) { t.gain = 0.0f; t.active = false; continue; }

                if (++t.age == t.gate) fadeOut (t);

                if (i == cur && t.loopLen > 0.0 && t.step >= 0.0f)
                {
                    t.travelled += std::abs (inc);
                    if (t.travelled >= t.loopLen) needLoop = true;
                }
            }

            if (needLoop)
            {
                const Tap old = taps[(size_t) cur];
                trigger (old.loopStart, old.rate, old.gate, old.loopLen);
            }

            L[s] += l * gL;
            R[s] += r * gR;
        }
    }

private:
    struct Tap
    {
        double pos = 0, rate = 1, loopStart = 0, loopLen = 0, travelled = 0;
        float gain = 0, step = 0;
        int age = 0, gate = INT_MAX;
        bool active = false;
    };

    void fadeOut (Tap& t) const
    {
        if (t.active && t.step >= 0.0f)
            t.step = -juce::jmax (t.gain, 1.0e-4f) / (float) xfade;
    }

    static float read (const SampleData& sd, int ch, double pos, int len)
    {
        const int c = juce::jmin (ch, sd.audio.getNumChannels() - 1);
        const auto* d = sd.audio.getReadPointer (c);
        const int i0 = (int) pos;
        const int i1 = i0 + 1 < len ? i0 + 1 : 0;
        const float f = (float) (pos - i0);
        return d[i0] + (d[i1] - d[i0]) * f;
    }

    std::array<Tap, 4> taps {};
    int cur = 0;
    int xfade = 192;
};
} // namespace bc
